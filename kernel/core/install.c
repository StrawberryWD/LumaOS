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
};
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
