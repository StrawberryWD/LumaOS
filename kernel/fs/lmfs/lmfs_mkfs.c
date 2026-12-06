/* kernel/fs/lmfs/lmfs_mkfs.c - DAY88: 在内核里格式化一个 LMFS 卷（给安装器用）。
 *
 * 这是 tools/mkfs.lmfs 的 C 移植：布局算法一字不差（doc/lmfs-spec.md）——
 *   卷内 LBA 0 保留 | LBA 1 超级块 | inode 位图 | 数据位图 | inode 表 | 数据区（起点取偶数 LBA，块号 b -> LBA = 数据区起点 + 2b）
 * 数据块位图“两遍逼近”收敛；块 0 是保留哨兵，块 1 是根目录（"." 和 ".."），inode 0 = 根目录。
 * 只写元数据区域和根目录块，数据区其余部分不动（分配时 lmfs_write 会把块尾补零，旧内容不会泄漏进新文件）。
 * 为什么要自己格式化而不是把主机上做好的镜像拷过去？因为分区大小是运行时才知道的（磁盘多大就多大）。 */
#include "lmfs.h"
#include "../../lib/string.h"
#include "../../drivers/block/block.h"

#define SEC 512u
#define BLK 1024u
#define DIRENT_SZ 64u

static uint32_t sectors_for(uint32_t bytes) { return (bytes + SEC - 1) / SEC; }

/* inode 数量：约每 8 KiB 一个，夹在 [256, 16384] 之间，并取 16 的倍数（inode 表正好填满整数个块）。 */
uint32_t lmfs_default_inodes(uint32_t total_sectors)
{
    uint32_t n = total_sectors / 16;
    if (n < 256) n = 256;
    if (n > 16384) n = 16384;
    return (n + 15) & ~15u;
}

static int wr(block_device_t *d, uint32_t lba, const uint8_t *buf)
{
    return d->write(d, lba, 1, buf) == 0 ? 0 : -1;
}

/* 写 n 个全零扇区 */
static int wzero(block_device_t *d, uint32_t lba, uint32_t n)
{
    static uint8_t z[SEC];
    memset(z, 0, sizeof z);
    for (uint32_t i = 0; i < n; i++) if (wr(d, lba + i, z)) return -1;
    return 0;
}

/* 写一张位图：前 nset_bits 个位里的 set[] 置 1（这里只有 0..k-1 连续的位），其余为 0；占 nsec 个扇区 */
static int wbitmap(block_device_t *d, uint32_t lba, uint32_t nsec, uint32_t nlow_bits)
{
    static uint8_t b[SEC];
    for (uint32_t s = 0; s < nsec; s++) {
        memset(b, 0, sizeof b);
        for (uint32_t bit = 0; bit < nlow_bits; bit++)
            if (bit / 8 / SEC == s) b[bit / 8 % SEC] |= (uint8_t)(1u << (bit % 8));
        if (wr(d, lba + s, b)) return -1;
    }
    return 0;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* lmfs_format(dev, vol_lba, total_sectors, inode_count)
 *   成功 0；卷太小 -2；写盘失败 -1。完成后用 lmfs_mount(dev, vol_lba, ...) 即可挂载。 */
int lmfs_format(block_device_t *dev, uint32_t vol_lba, uint32_t total_sectors, uint32_t inode_count)
{
    uint32_t ibm_lba = 2, ibm_sec = sectors_for((inode_count + 7) / 8);
    uint32_t dbm_lba = ibm_lba + ibm_sec;
    uint32_t it_sec = sectors_for(inode_count * 64);
    uint32_t dbm_sec = 1, nblocks = 0, data_lba = 0;
    int converged = 0;
    for (int it = 0; it < 4; it++) {
        uint32_t before = dbm_lba + dbm_sec + it_sec;
        data_lba = (before + 1) & ~1u;
        if (total_sectors <= data_lba + 2 * 2) return -2;           /* 连根目录块都放不下 */
        nblocks = (total_sectors - data_lba) / 2;          /* 每块 2 个扇区；别先乘 512：大盘会溢出 32 位 */
        uint32_t nb = sectors_for((nblocks + 7) / 8);
        if (nb == dbm_sec) { converged = 1; break; }
        dbm_sec = nb;
    }
    if (!converged) return -2;
    uint32_t it_lba = dbm_lba + dbm_sec;
    data_lba = (it_lba + it_sec + 1) & ~1u;
    if (total_sectors <= data_lba + 4) return -2;

    static uint8_t s[SEC];
    /* LBA 0：保留 */
    if (wzero(dev, vol_lba, 1)) return -1;
    /* LBA 1：超级块 <IHHIIIIIII476s> */
    memset(s, 0, sizeof s);
    put32(s + 0, 0x4C4D4653u); put16(s + 4, 1); put16(s + 6, 0);
    put32(s + 8, inode_count); put32(s + 12, nblocks);
    put32(s + 16, ibm_lba);    put32(s + 20, dbm_lba);
    if (wr(dev, vol_lba + 1, s)) return -1;
    /* 位图：inode 0（根）已用；数据块 0（哨兵）和 1（根目录）已用 */
    if (wbitmap(dev, vol_lba + ibm_lba, ibm_sec, 1)) return -1;
    if (wbitmap(dev, vol_lba + dbm_lba, dbm_sec, 2)) return -1;
    /* inode 表：槽 0 = 根目录 <IIB3x8III12x>：file_size=1024, created=0, type=2, direct[0]=1 */
    memset(s, 0, sizeof s);
    put32(s + 0, BLK); s[8] = 2; put32(s + 12, 1);
    if (wr(dev, vol_lba + it_lba, s)) return -1;
    if (it_sec > 1 && wzero(dev, vol_lba + it_lba + 1, it_sec - 1)) return -1;
    /* 根目录块（数据块 1 = 数据区起点 + 2 个扇区）：槽 0 ".", 槽 1 ".."，inode 0；<IBB2x56s> */
    uint32_t root_lba = vol_lba + data_lba + 2;
    memset(s, 0, sizeof s);
    put32(s + 0, 0); s[4] = 1; s[5] = 1; s[8] = '.';
    put32(s + DIRENT_SZ, 0); s[DIRENT_SZ + 4] = 1; s[DIRENT_SZ + 5] = 2; s[DIRENT_SZ + 8] = '.'; s[DIRENT_SZ + 9] = '.';
    if (wr(dev, root_lba, s)) return -1;
    if (wzero(dev, root_lba + 1, 1)) return -1;
    return 0;
}
