/* kernel/core/hdroot.c - DAY90: mount the installed system volume as HD0. See hdroot.h. */
#include "hdroot.h"
#include "bootinfo.h"
#include "kernel.h"
#include "config.h"
#include "../lib/string.h"
#include "../lib/font24.h"
#include "../drivers/block/block.h"
#include "../drivers/block/ide.h"
#include "../drivers/block/mbr.h"
#include "../fs/lmfs/lmfs.h"
#include "../fs/lmfs/lmfs_vfs.h"
#include "../fs/vfs/vfs.h"

static int g_installed;
int hdroot_installed(void) { return g_installed; }

/* read a whole file (<= max bytes) from an LMFS volume by path */
static int lmfs_read_path(lmfs_fs_t *fs, const char *path, void *buf, uint32_t max)
{
    uint32_t ino;
    lmfs_inode_t n;
    if (lmfs_resolve_path(fs, LMFS_ROOT_INODE_NUM, path, &ino) != 0) return -1;
    if (lmfs_read_inode(fs, ino, &n) != 0 || n.type != LMFS_TYPE_FILE || n.file_size > max) return -1;
    return lmfs_read(fs, ino, buf, n.file_size, 0) == (int)n.file_size ? (int)n.file_size : -1;
}

int hdroot_init(void)
{
    if (boot_is_cd()) return -1;
    block_device_t *d = ide0_block_device();
    static uint8_t s0[512], rec[512];
    if (!d || d->read(d, 0, 1, s0) != 0) return -1;
    mbr_partition_entry_t e[MBR_PARTITION_COUNT];
    if (mbr_parse(s0, e) != 0) return -1;
    int pi = -1;
    for (int i = 0; i < MBR_PARTITION_COUNT; i++)
        if (e[i].type == MBR_PART_TYPE_LUMA && e[i].status == MBR_STATUS_ACTIVE) { pi = i; break; }
    if (pi < 0) return -1;
    if (d->read(d, INSTALL_REC_LBA, 1, rec) != 0) return -1;
    if (memcmp(rec, INSTALL_REC_MAGIC, 6) != 0) return -1;
    uint32_t rec_start = (uint32_t)rec[12] | ((uint32_t)rec[13] << 8) | ((uint32_t)rec[14] << 16) | ((uint32_t)rec[15] << 24);
    if (rec_start != e[pi].lba_start) return -1;                           /* 安装记录和分区表对不上：不当成已安装系统 */

    printf("[hd]   installed LumaOS found: partition %d, LMFS @LBA %u (%u sectors)\n", pi + 1, (unsigned)e[pi].lba_start, (unsigned)e[pi].sector_count);
    filesystem_t *fs = lmfs_vfs_mount(d, e[pi].lba_start);
    if (!fs) { console_write_color("[hd]   FAIL: LMFS mount of the system partition\n", COLOR_ERROR); return -1; }

    lmfs_fs_t *lf = (lmfs_fs_t *)fs->fs_private;
    config_defaults();
    static unsigned char fbuf[1024];
    int fn = lmfs_read_path(lf, "System/Fonts/sys8x8.fnt", fbuf, sizeof fbuf);
    if (fn < 0) console_write_color("[hd]   font: System/Fonts/sys8x8.fnt missing - built-in font stays\n", COLOR_WARNING);
    else if (font_load(fbuf, (unsigned)fn, "HD0/System/Fonts/sys8x8.fnt") != 0) console_write_color("[hd]   font: invalid LFNT - built-in font stays\n", COLOR_ERROR);
    else printf("[hd]   font: loaded %d bytes from HD0/System/Fonts/sys8x8.fnt (checksum 0x%08X)\n", fn, font_checksum());
    int f24 = font24_load_hd(lf);
    if (f24 < 0) printf("[hd]   font24: System/Fonts/asc24.bin + hzk24.bin.0-3 not usable (err %d) - 8x8 font only\n", f24);
    else printf("[hd]   font24: asc24+hzk24 loaded from HD0/System/Fonts (checksum 0x%08X)\n", font24_checksum());
    static char cbuf[2048];
    int cn = lmfs_read_path(lf, "System/Etc/lumaos.cfg", cbuf, sizeof cbuf);
    if (cn < 0) console_write_color("[hd]   config: System/Etc/lumaos.cfg missing - defaults\n", COLOR_WARNING);
    else {
        int keys = config_parse(cbuf, (unsigned)cn);
        g_cfg.loaded = 1;
        strcpy(g_cfg.source, "HD0/System/Etc/lumaos.cfg");
        printf("[hd]   config: %d keys from HD0/System/Etc/lumaos.cfg (%d lines, %d errors)\n", keys, g_cfg.lines, g_cfg.errors);
    }
    char slot[8];
    if (vfs_register_mount_named(fs, "HD0", slot) != 0) return -1;         /* 最后注册：成为当前根 */
    g_installed = 1;
    printf("[hd]   system volume mounted as %s (installed system)\n", slot);
    return 0;
}
