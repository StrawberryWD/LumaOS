/* kernel/core/install.c - DAY89: 安装器的“复制引擎”。
 *
 * 把光盘里的系统（RAM0：BOOT/LMFS.IMG 的整棵目录树）加上光盘上的字体/配置，复制到 Day 88 格式化好的目标卷。
 * 为什么做成“一步一个文件”的状态机，而不是一个大调用？因为复制要几秒钟：用户态的安装向导要在两步之间重画进度条、
 * 响应“取消”按钮。所以内核只提供：
 *   COPY_BEGIN     扫描源树（广度优先，父目录一定排在子项前面），列出所有条目，返回条目总数
 *   COPY_STEP      复制下一个条目（目录：mkdir；文件：create + write + **读回逐字节比对**）。
 *                  返回 1 = 还有；0 = 全部完成（并做了一次目标卷 fsck）；负数 = 出错（进度里能看到出错的文件名）
 *   COPY_PROGRESS  读取 {已完成条目, 总条目, 已复制字节, 状态, 当前文件名}
 * 安全：只在 Live 模式；目标卷没格式化好（diskctl_target()==NULL）就拒绝 BEGIN；任何一步校验失败立刻停下，
 * 不会“假装成功”。目标卷在 MBR 写入（第 5 阶段）之前根本不可引导，所以失败不会留下半成品系统。 */
#include "kernel.h"
#include "diskctl.h"
#include "bootinfo.h"
#include "errno.h"
#include "../lib/string.h"
#include "../fs/lmfs/lmfs.h"
#include "../fs/vfs/vfs.h"
#include "../fs/iso9660/iso9660.h"
#include "hdroot.h"
#include "../drivers/block/block.h"
#include "../drivers/block/ide.h"

#define XFER_PHYS 0x00590000u          /* 同 fsops.c：.bss 之外的 256 KB 中转区 */
#define XFER_MAX  (256u * 1024u)
#define MAX_ITEMS 512

typedef struct {
    uint16_t parent;                   /* 父条目下标（目录条目 0 = 根） */
    uint8_t  is_dir;
    uint32_t src_ino;                  /* 源卷 inode */
    uint32_t tgt_ino;                  /* 目标卷 inode（复制后才有） */
    uint32_t size;
    char     name[LMFS_NAME_MAX + 1];
} item_t;

static item_t g_items[MAX_ITEMS];
static uint32_t g_n, g_next;           /* 条目数 / 下一个要复制的条目（0 号是根，从 1 开始） */
static uint32_t g_extra_next;          /* 额外步骤（光盘上的字体/配置、目录骨架）的进度 */
static uint32_t g_bytes;
static int g_state;                    /* INSTALL_IDLE/RUNNING/DONE/ERROR */
static char g_cur[LMFS_NAME_MAX + 1];
static lmfs_fs_t *g_src;

/* 额外步骤：安装态内核启动时要读的资源 + 目录骨架（doc/installer-spec.md §2） */
typedef struct { const char *kind, *a, *b; } extra_t;
static const extra_t g_extras[] = {
    { "mkdir", "System/Fonts", 0 }, { "mkdir", "System/Etc", 0 },
    { "mkdir", "Administrator", 0 }, { "mkdir", "User", 0 }, { "mkdir", "User/User_1", 0 },
    { "cd", "FONTS/SYS8X8.FNT", "System/Fonts/sys8x8.fnt" },
    { "cd", "ETC/LUMAOS.CFG",   "System/Etc/lumaos.cfg" },
    /* DAY92: 5.1 中文桌面的 24 点阵字库。asc24.bin 12288 B 一个文件；hzk24.bin 636192 B 超过 LMFS 1.0 单文件上限
     * （8 直接块 + 1 个索引块 = 264 KB），所以装到硬盘时拆成 4 段 hzk24.bin.0..3（每段 159048 B = 2209 个字形） */
    { "cd",      "FONTS/ASC24.BIN", "System/Fonts/asc24.bin" },
    { "cdsplit", "FONTS/HZK24.BIN", "System/Fonts/hzk24.bin" },     /* 636192 B -> 4 parts */
    /* DAY99: the crisp 14 px UI font (16x16 cells, 32 B per glyph): asc14 8448 B one file; hzk14 282752 B -> 3 parts, hzk14t 438592 B -> 4 parts of 131072 B */
    { "cd",      "FONTS/ASC14.BIN", "System/Fonts/asc14.bin" },
    { "cdsplit32", "FONTS/HZK14.BIN",  "System/Fonts/hzk14.bin" },
    { "cdsplit32", "FONTS/HZK14T.BIN", "System/Fonts/hzk14t.bin" },
    { "cdsplit", "FONTS/HZK24T.BIN", "System/Fonts/hzk24t.bin" },   /* DAY96: Traditional Chinese (Big5, 13706 chars) 986832 B -> 7 parts, the last one shorter */
};
#define HZK_PART_BYTES 159048u         /* = 94*94*72 / 4，必须是 72 的整数倍（一个字形 72 字节），内核按段号 * 段长 + 偏移取字形 */
#define N_EXTRAS ((uint32_t)(sizeof g_extras / sizeof g_extras[0]))

static void set_cur(const char *s) { strncpy(g_cur, s, sizeof g_cur - 1); g_cur[sizeof g_cur - 1] = 0; }

int install_begin(void)
{
    if (!boot_is_cd()) return -LUMA_EPERM;
    lmfs_fs_t *tgt = (lmfs_fs_t *)diskctl_target();
    if (!tgt) return -LUMA_ENODEV;                           /* 还没格式化 */
    filesystem_t *ram = vfs_lookup_mount("RAM0");
    if (!ram || !ram->fs_private) return -LUMA_ENODEV;
    g_src = (lmfs_fs_t *)ram->fs_private;
    g_n = 1; g_next = 1; g_extra_next = 0; g_bytes = 0; g_state = INSTALL_RUNNING; g_cur[0] = 0;
    g_items[0].parent = 0; g_items[0].is_dir = 1; g_items[0].src_ino = LMFS_ROOT_INODE_NUM; g_items[0].tgt_ino = LMFS_ROOT_INODE_NUM;
    g_items[0].size = 0; g_items[0].name[0] = 0;
    for (uint32_t i = 0; i < g_n; i++) {                      /* 广度优先：队列就是 g_items 本身 */
        if (!g_items[i].is_dir) continue;
        for (uint32_t k = 0;; k++) {
            static lmfs_dirlist_entry_t e;
            int r = lmfs_dir_entry_at(g_src, g_items[i].src_ino, k, &e);
            if (r == 1) break;
            if (r != 0) { g_state = INSTALL_ERROR; return -LUMA_EIO; }
            if (!strcmp(e.name, ".") || !strcmp(e.name, "..")) continue;
            if (g_n >= MAX_ITEMS) { g_state = INSTALL_ERROR; return -LUMA_ENOSPC; }
            item_t *it = &g_items[g_n++];
            it->parent = (uint16_t)i; it->is_dir = (e.type == LMFS_TYPE_DIR);
            it->src_ino = e.inode_num; it->tgt_ino = 0; it->size = e.size;
            strncpy(it->name, e.name, sizeof it->name - 1); it->name[sizeof it->name - 1] = 0;
        }
    }
    return (int)((g_n - 1) + N_EXTRAS);
}

/* 目标卷里按路径逐级找/建目录；返回最后一级的 inode */
static int tgt_mkdir_p(lmfs_fs_t *t, const char *path, uint32_t *out)
{
    uint32_t cur = LMFS_ROOT_INODE_NUM;
    char seg[LMFS_NAME_MAX + 1];
    while (*path) {
        int n = 0;
        while (path[n] && path[n] != '/') n++;
        if (n == 0 || n > LMFS_NAME_MAX) return -LUMA_ENAMETOOLONG;
        memcpy(seg, path, (size_t)n); seg[n] = 0;
        uint32_t next;
        if (lmfs_lookup(t, cur, seg, &next) != 0) {
            if (lmfs_mkdir(t, cur, seg, &next) != 0) return -LUMA_ENOSPC;
        }
        cur = next;
        path += n; if (*path == '/') path++;
    }
    *out = cur;
    return 0;
}

/* 把 buf[0..size) 作为文件 dir_ino/name 写入目标卷，并读回比对；成功 0 */
static int tgt_put_verify(lmfs_fs_t *t, uint32_t dir_ino, const char *name, const uint8_t *buf, uint32_t size, uint32_t *out_ino)
{
    uint32_t ino;
    if (lmfs_create(t, dir_ino, name, &ino) != 0) return -LUMA_ENOSPC;
    if (size && lmfs_write(t, ino, buf, size) < 0) return -LUMA_ENOSPC;
    static uint8_t chk[4096];
    for (uint32_t off = 0; off < size; off += sizeof chk) {
        uint32_t n = size - off < sizeof chk ? size - off : (uint32_t)sizeof chk;
        if (lmfs_read(t, ino, chk, n, off) != (int)n) return -LUMA_EIO;
        if (memcmp(chk, buf + off, n) != 0) return -LUMA_EIO;          /* 读回和源不一样：整个安装失败 */
    }
    lmfs_inode_t node;
    if (lmfs_read_inode(t, ino, &node) != 0 || node.file_size != size) return -LUMA_EIO;
    if (out_ino) *out_ino = ino;
    return 0;
}

static int final_check(lmfs_fs_t *t)
{
    lmfs_fsck_report_t r;
    int fr = lmfs_fsck(t, &r);
    if (fr == -1) return -LUMA_EIO;
    if (fr == 0 && (r.leaked_blocks || r.missing_blocks || r.dup_blocks || r.bad_ptrs || r.orphan_inodes || r.bad_inodes || r.free_mismatch))
        return -LUMA_EUCLEAN;
    return 0;
}

int install_step(void)
{
    if (!boot_is_cd()) return -LUMA_EPERM;
    if (g_state != INSTALL_RUNNING) return -LUMA_EINVAL;
    lmfs_fs_t *t = (lmfs_fs_t *)diskctl_target();
    if (!t) { g_state = INSTALL_ERROR; return -LUMA_ENODEV; }
    uint8_t *xfer = (uint8_t *)XFER_PHYS;
    int r = 0;
    if (g_next < g_n) {
        item_t *it = &g_items[g_next];
        set_cur(it->name);
        uint32_t parent_ino = g_items[it->parent].tgt_ino;
        if (it->is_dir) {
            if (lmfs_mkdir(t, parent_ino, it->name, &it->tgt_ino) != 0) r = -LUMA_ENOSPC;
        } else if (it->size > XFER_MAX) {
            r = -LUMA_EFBIG;
        } else if (it->size && lmfs_read(g_src, it->src_ino, xfer, it->size, 0) != (int)it->size) {
            r = -LUMA_EIO;
        } else {
            r = tgt_put_verify(t, parent_ino, it->name, xfer, it->size, &it->tgt_ino);
            if (r == 0) g_bytes += it->size;
        }
        g_next++;
    } else if (g_extra_next < N_EXTRAS) {
        const extra_t *e = &g_extras[g_extra_next++];
        set_cur(e->b ? e->b : e->a);
        uint32_t ino;
        if (!strcmp(e->kind, "mkdir")) {
            r = tgt_mkdir_p(t, e->a, &ino);
        } else if (!strcmp(e->kind, "cdsplit") || !strcmp(e->kind, "cdsplit32")) {                  /* DAY92: 光盘上的大文件 -> 目标卷里的 name.0 .. name.N */
            iso_entry_t ie;
            const uint32_t PB = !strcmp(e->kind, "cdsplit32") ? 131072u : HZK_PART_BYTES;       /* part size: 24-dot = 159048 (2209 x 72), 14 px = 131072 (4096 x 32) */
            if (iso9660_lookup(e->a, &ie) != 0 || ie.size == 0 || ie.size % (PB == HZK_PART_BYTES ? 72u : 32u)) { r = -LUMA_EIO; }
            else {
                char dir[LMFS_NAME_MAX * 2 + 2], nm[LMFS_NAME_MAX + 1];
                const char *last = e->b;
                for (const char *q = e->b; *q; q++) if (*q == '/') last = q;
                size_t dl = (size_t)(last - e->b);
                memcpy(dir, e->b, dl); dir[dl] = 0;
                r = tgt_mkdir_p(t, dir, &ino);
                uint32_t nparts = (ie.size + PB - 1) / PB;
                for (uint32_t part = 0; r == 0 && part < nparts; part++) {
                    uint32_t len = ie.size - part * PB < PB ? ie.size - part * PB : PB;
                    size_t ln = strlen(last + 1);
                    memcpy(nm, last + 1, ln); nm[ln] = '.'; nm[ln + 1] = (char)('0' + part); nm[ln + 2] = 0;
                    if (iso9660_read(&ie, part * PB, xfer, len) != (int)len) { r = -LUMA_EIO; break; }
                    r = tgt_put_verify(t, ino, nm, xfer, len, 0);
                    if (r == 0) g_bytes += len;
                }
            }
        } else {                                                   /* 光盘文件 -> 目标卷 */
            int n = iso9660_read_file(e->a, xfer, XFER_MAX);
            if (n < 0) r = -LUMA_EIO;
            else {
                char dir[LMFS_NAME_MAX * 2 + 2];
                const char *slash = e->b, *last = e->b;
                for (; *slash; slash++) if (*slash == '/') last = slash;
                size_t dl = (size_t)(last - e->b);
                memcpy(dir, e->b, dl); dir[dl] = 0;
                r = tgt_mkdir_p(t, dir, &ino);
                if (r == 0) r = tgt_put_verify(t, ino, last + 1, xfer, (uint32_t)n, 0);
                if (r == 0) g_bytes += (uint32_t)n;
            }
        }
    }
    if (r) { g_state = INSTALL_ERROR; return r; }
    if (g_next >= g_n && g_extra_next >= N_EXTRAS) {
        r = final_check(t);
        if (r) { g_state = INSTALL_ERROR; return r; }
        g_state = INSTALL_DONE;
        set_cur("");
        return 0;
    }
    return 1;
}

void install_progress(install_progress_t *p)
{
    memset(p, 0, sizeof *p);
    uint32_t total = g_state == INSTALL_IDLE ? 0 : (g_n - 1) + N_EXTRAS;
    p->total = total;
    p->done = g_state == INSTALL_IDLE ? 0 : (g_next - 1) + g_extra_next;
    if (g_state == INSTALL_DONE) p->done = total;
    p->bytes = g_bytes;
    p->state = (uint32_t)g_state;
    strncpy(p->cur, g_cur, sizeof p->cur - 1);
}

/* ---------------------------------------------------------------------------------------------------------------------
 * 第 5 阶段：写引导（Day 90）。顺序是安全设计的核心——**最后才写 MBR**：
 *   1. 内核 kernel.bin  -> LBA 6..   （从光盘按 32 KB 一块流式拷贝，不受缓冲区大小限制，写完读回再和光盘逐块比对）
 *   2. loader.bin       -> LBA 1..4
 *   3. 安装记录         -> LBA 1030  （魔数 "LINST1" + 版本 + 内核大小/校验和 + 分区起点/大小；内核启动时靠它确认“这是装好的系统”）
 *   4. MBR（引导代码 + 分区表 Active）-> LBA 0，写完读回比对
 * 前三步任何一步失败：LBA 0 还是原样（旧磁盘的引导不受影响，或者空盘本来就不能启动），整个过程可以重试。
 * --------------------------------------------------------------------------------------------------------------------- */
#define KERNEL_LBA   6u
#define KERNEL_MAX   (1024u * 512u)       /* loader 固定读 1024 个扇区 */
#define CHUNK        (32u * 1024u)

static uint32_t sum32(uint32_t h, const uint8_t *p, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) h = (h << 5) - h + p[i];                  /* h*31 + b */
    return h;
}

int install_boot(void)
{
    if (!boot_is_cd()) return -LUMA_EPERM;
    if (!diskctl_target()) return -LUMA_ENODEV;                                 /* 必须已经格式化并复制过 */
    if (g_state != INSTALL_DONE) return -LUMA_EINVAL;                           /* 复制没成功完成，不准写引导 */
    block_device_t *d = ide0_block_device();
    uint32_t pst, pn;
    int r = diskctl_plan(&pst, &pn);
    if (r) return r;
    static uint8_t a[CHUNK], b[512];
    iso_entry_t ke, le;
    if (iso9660_lookup("BOOT/KERNEL.BIN", &ke) != 0 || ke.is_dir || ke.size == 0 || ke.size > KERNEL_MAX) return -LUMA_EIO;
    if (iso9660_lookup("BOOT/LOADER.BIN", &le) != 0 || le.is_dir || le.size == 0 || le.size > 4 * 512) return -LUMA_EIO;

    /* 1. 内核：光盘 -> 磁盘（逐块），同时算校验和 */
    uint32_t h = 0;
    for (uint32_t off = 0; off < ke.size; off += CHUNK) {
        uint32_t n = ke.size - off < CHUNK ? ke.size - off : CHUNK;
        memset(a, 0, sizeof a);
        if (iso9660_read(&ke, off, a, n) != (int)n) return -LUMA_EIO;
        h = sum32(h, a, n);
        uint32_t secs = (n + 511) / 512;
        for (uint32_t i = 0; i < secs; i++)
            if (d->write(d, KERNEL_LBA + off / 512 + i, 1, a + i * 512) != 0) return -LUMA_EIO;
    }
    /* 读回比对：磁盘 vs 光盘 */
    for (uint32_t off = 0; off < ke.size; off += 512) {
        uint32_t n = ke.size - off < 512 ? ke.size - off : 512;
        static uint8_t c[512];
        memset(c, 0, sizeof c);
        if (iso9660_read(&ke, off, c, n) != (int)n) return -LUMA_EIO;
        if (d->read(d, KERNEL_LBA + off / 512, 1, b) != 0 || memcmp(b, c, 512) != 0) return -LUMA_EIO;
    }
    /* 2. loader：LBA 1..4（不足 4 扇区补零） */
    {
        static uint8_t lb[4 * 512], lc[4 * 512];
        memset(lb, 0, sizeof lb);
        if (iso9660_read(&le, 0, lb, le.size) != (int)le.size) return -LUMA_EIO;
        for (uint32_t i = 0; i < 4; i++) if (d->write(d, 1 + i, 1, lb + i * 512) != 0) return -LUMA_EIO;
        for (uint32_t i = 0; i < 4; i++) {
            if (d->read(d, 1 + i, 1, lc + i * 512) != 0) return -LUMA_EIO;
        }
        if (memcmp(lb, lc, sizeof lb) != 0) return -LUMA_EIO;
    }
    /* 3. 安装记录 */
    {
        static uint8_t rec[512], rb[512];
        memset(rec, 0, sizeof rec);
        memcpy(rec, INSTALL_REC_MAGIC, 6);
        rec[8] = 1;                                                              /* 记录版本 */
        rec[12] = (uint8_t)pst; rec[13] = (uint8_t)(pst >> 8); rec[14] = (uint8_t)(pst >> 16); rec[15] = (uint8_t)(pst >> 24);
        rec[16] = (uint8_t)pn;  rec[17] = (uint8_t)(pn >> 8);  rec[18] = (uint8_t)(pn >> 16);  rec[19] = (uint8_t)(pn >> 24);
        rec[20] = (uint8_t)ke.size; rec[21] = (uint8_t)(ke.size >> 8); rec[22] = (uint8_t)(ke.size >> 16); rec[23] = (uint8_t)(ke.size >> 24);
        rec[24] = (uint8_t)h; rec[25] = (uint8_t)(h >> 8); rec[26] = (uint8_t)(h >> 16); rec[27] = (uint8_t)(h >> 24);
        strcpy((char *)rec + 32, "LumaOS 5.0 installed by Setup");
        if (d->write(d, INSTALL_REC_LBA, 1, rec) != 0) return -LUMA_EIO;
        if (d->read(d, INSTALL_REC_LBA, 1, rb) != 0 || memcmp(rec, rb, 512) != 0) return -LUMA_EIO;
    }
    /* 4. 最后：MBR（引导代码 + 分区表，Active），写完读回比对 */
    return diskctl_write_mbr();
}
