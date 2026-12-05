/* kernel/core/diskctl.h - DAY86: 给用户态安装器（setup.sw）用的磁盘访问。
 *
 * 用户态不能 out 端口，安装器通过三个系统调用访问“原始磁盘”（见 doc/installer-spec.md §5）：
 *   35 SYS_DISK_INFO (idx, luma_diskinfo_t *out)              磁盘信息 + MBR 分区表摘要
 *   36 SYS_DISK_READ (idx, lba, count, buf)                   读 1..128 个扇区，返回 count
 *   37 SYS_DISK_WRITE(idx, lba, count, buf)                   写扇区。只有光盘启动（Live 模式）才允许，否则 -EPERM
 * 目前只有 IDE 主通道主盘（idx 0）；没有盘 -ENODEV，idx 越界 -EINVAL，lba+count 越界 -EINVAL，坏指针 -EFAULT。
 * 特权判断在内核里（boot_is_cd()），不信用户态传来的任何标志。 */
#ifndef LUMA_DISKCTL_H
#define LUMA_DISKCTL_H
#include <stdint.h>

#define DISK_MAX_COUNT    128      /* 一次最多读写的扇区数 */
#define DISKINFO_F_PRESENT 1
#define DISKINFO_F_MBR     2       /* LBA 0 有 0xAA55 签名 */

typedef struct {
    uint32_t sectors;              /* 总扇区数（512 B） */
    uint32_t flags;
    char     model[44];
    uint32_t ptype[4];             /* MBR 4 个分区项：类型（0=空）、起点、扇区数、Active(0/1) */
    uint32_t pstart[4];
    uint32_t psize[4];
    uint32_t pactive[4];
} luma_diskinfo_t;

int diskctl_count(void);                                   /* 探测到的磁盘数（0 或 1） */
int diskctl_info(int idx, luma_diskinfo_t *out);           /* 0 / -errno（内核内部，不检查用户指针） */
int diskctl_read (int idx, uint32_t lba, uint32_t count, void *buf);   /* 内核缓冲区；0 / -errno */
int diskctl_write(int idx, uint32_t lba, uint32_t count, const void *buf);
#endif
