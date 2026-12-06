/* kernel/core/diskctl.c - DAY86: 磁盘探测与受限的原始读写（原理见 diskctl.h）。
 * 探测只在第一次被问到时做一次 IDENTIFY（启动路径不变）；写之后会重新读一次 MBR，所以分区表摘要总是新的。 */
#include "kernel.h"
#include "diskctl.h"
#include "bootinfo.h"
#include "errno.h"
#include "../lib/string.h"
#include "../drivers/block/ide.h"
#include "../drivers/block/block.h"
#include "../drivers/block/mbr.h"
#include "../fs/iso9660/iso9660.h"
#include "../fs/lmfs/lmfs.h"

static int      g_probed, g_present;
static uint32_t g_sectors;
static char     g_model[44];

static void probe(void)
{
    if (g_probed) return;
    g_probed = 1;
    char m[41];
    uint32_t n = 0;
    if (ide_identify(m, &n) == 0 && n > 0) {
        g_present = 1;
        g_sectors = n;
        memset(g_model, 0, sizeof g_model);
        strncpy(g_model, m, sizeof g_model - 1);
    }
}

int diskctl_count(void) { probe(); return g_present ? 1 : 0; }

int diskctl_info(int idx, luma_diskinfo_t *o)
{
    probe();
    if (idx < 0 || idx > 0) return -LUMA_EINVAL;
    if (!g_present) return -LUMA_ENODEV;
    memset(o, 0, sizeof *o);
    o->sectors = g_sectors;
    o->flags = DISKINFO_F_PRESENT;
    memcpy(o->model, g_model, sizeof o->model);
    static uint8_t s0[512];
    if (ide0_block_device()->read(ide0_block_device(), 0, 1, s0) == 0 &&
        s0[MBR_SIGNATURE_OFFSET] == MBR_SIGNATURE_BYTE0 && s0[MBR_SIGNATURE_OFFSET + 1] == MBR_SIGNATURE_BYTE1) {
        mbr_partition_entry_t e[MBR_PARTITION_COUNT];
        if (mbr_parse(s0, e) == 0) {
            o->flags |= DISKINFO_F_MBR;
            for (int i = 0; i < MBR_PARTITION_COUNT; i++) {
                o->ptype[i] = e[i].type; o->pstart[i] = e[i].lba_start;
                o->psize[i] = e[i].sector_count; o->pactive[i] = (e[i].status == MBR_STATUS_ACTIVE);
            }
        }
    }
    return 0;
}

static int check(int idx, uint32_t lba, uint32_t count)
{
    probe();
    if (idx != 0) return -LUMA_EINVAL;
    if (!g_present) return -LUMA_ENODEV;
    if (count == 0 || count > DISK_MAX_COUNT) return -LUMA_EINVAL;
    if (lba >= g_sectors || count > g_sectors - lba) return -LUMA_EINVAL;
    return 0;
}

int diskctl_read(int idx, uint32_t lba, uint32_t count, void *buf)
{
    int r = check(idx, lba, count);
    if (r) return r;
    block_device_t *d = ide0_block_device();
    for (uint32_t i = 0; i < count; i++)
        if (d->read(d, lba + i, 1, (uint8_t *)buf + i * 512) != 0) return -LUMA_EIO;
    return 0;
}

int diskctl_write(int idx, uint32_t lba, uint32_t count, const void *buf)
{
    if (!boot_is_cd()) return -LUMA_EPERM;          /* 只有 Live 模式（安装介质启动）才能写原始磁盘 */
    int r = check(idx, lba, count);
    if (r) return r;
    block_device_t *d = ide0_block_device();
    for (uint32_t i = 0; i < count; i++)
        if (d->write(d, lba + i, 1, (const uint8_t *)buf + i * 512) != 0) return -LUMA_EIO;
    return 0;
}

int diskctl_plan(uint32_t *start, uint32_t *count)
{
    probe();
    if (!g_present) return -LUMA_ENODEV;
    if (g_sectors < DISK_PART_START + DISK_PART_MIN) return -LUMA_ENOSPC;
    *start = DISK_PART_START;
    *count = g_sectors - DISK_PART_START;
    return 0;
}

int diskctl_write_mbr(void)
{
    if (!boot_is_cd()) return -LUMA_EPERM;
    uint32_t st, n;
    int r = diskctl_plan(&st, &n);
    if (r) return r;
    static uint8_t sec[512], back[512];
    memset(sec, 0, sizeof sec);
    int got = iso9660_read_file("BOOT/MBR.BIN", sec, sizeof sec);
    if (got != 512 || sec[510] != 0x55 || sec[511] != 0xAA) return -LUMA_EIO;   /* 光盘上的 MBR 必须是完整的 512 字节引导扇区 */
    for (int i = MBR_PARTITION_TABLE_OFFSET; i < 510; i++) sec[i] = 0;            /* 只留引导代码（0..445），分区表由我们生成 */
    mbr_build(sec, MBR_PART_TYPE_LUMA, st, n, 1);
    block_device_t *d = ide0_block_device();
    if (d->write(d, 0, 1, sec) != 0) return -LUMA_EIO;
    if (d->read(d, 0, 1, back) != 0 || memcmp(sec, back, 512) != 0) return -LUMA_EIO;
    return 0;
}

/* DAY88: 目标卷。lmfs_vfs 只有一个全局挂载实例（给 RAM0 / HD0 用），所以目标卷不走 VFS，
 * 直接持有自己的 lmfs_fs_t，复制引擎（Day 89）用 lmfs_create/lmfs_mkdir/lmfs_write 操作它。 */
static lmfs_fs_t g_tgt;
static int g_tgt_ok;

void *diskctl_target(void) { return g_tgt_ok ? (void *)&g_tgt : 0; }

int diskctl_format(void)
{
    if (!boot_is_cd()) return -LUMA_EPERM;
    g_tgt_ok = 0;
    uint32_t st, n;
    int r = diskctl_plan(&st, &n);
    if (r) return r;
    block_device_t *d = ide0_block_device();
    r = lmfs_format(d, st, n, lmfs_default_inodes(n));
    if (r == -2) return -LUMA_ENOSPC;
    if (r) return -LUMA_EIO;
    if (lmfs_mount(d, st, &g_tgt) != 0) return -LUMA_EIO;          /* 立刻挂载：超级块校验 + 数位图 */
    lmfs_fsck_report_t rep;
    int fr = lmfs_fsck(&g_tgt, &rep);
    if (fr == 0 && (rep.leaked_blocks || rep.missing_blocks || rep.dup_blocks || rep.bad_ptrs ||
                    rep.orphan_inodes || rep.bad_inodes || rep.free_mismatch)) return -LUMA_EIO;
    if (fr == -1) return -LUMA_EIO;                                 /* -2 = 卷太大放不下标记表：跳过 fsck，挂载校验已通过 */
    g_tgt_ok = 1;
    return 0;
}
