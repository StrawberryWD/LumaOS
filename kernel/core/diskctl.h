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

/* DAY87/88...: 38 SYS_SETUP_OP (op, arg)  —— 安装器的“高层操作”，都只允许 Live 模式（-EPERM），都在内核里自己算参数，不信任用户态：
 *   SETUP_OP_PLAN      arg = 用户 u32[2]：写入 {分区起点, 分区扇区数}（起点固定 2048，大小 = 总扇区 - 2048，至少 16 MiB，否则 -ENOSPC）
 *   SETUP_OP_WRITE_MBR 用光盘 BOOT/MBR.BIN 的引导代码 + 按 PLAN 生成的分区表（类型 0x4C、Active）写 LBA 0，并读回比对 */
#define SETUP_OP_PLAN       1
#define SETUP_OP_WRITE_MBR  2
#define SETUP_OP_FORMAT     3       /* DAY88: 按 PLAN 格式化目标分区为 LMFS，挂载并 fsck；0 = 全部干净 */
#define SETUP_OP_COPY_BEGIN 4       /* DAY89: 扫描源树，返回条目总数（需要先 FORMAT） */
#define SETUP_OP_COPY_STEP  5       /* 复制下一个条目：1 还有，0 全部完成（已 fsck），<0 出错 */
#define SETUP_OP_PROGRESS   6       /* arg = install_progress_t* */
#define SETUP_OP_REBOOT     8       /* DAY90: 安装完成后重启（仅 Live 模式；Finish 按钮用） */
#define SETUP_OP_BOOT       7       /* DAY90: 写引导：内核(LBA 6..) -> loader(LBA 1..4) -> 安装记录(LBA 1030) -> 最后 MBR(LBA 0)；需要复制已成功完成 */
#define INSTALL_IDLE 0
#define INSTALL_RUNNING 1
#define INSTALL_DONE 2
#define INSTALL_ERROR 3
typedef struct { uint32_t done, total, bytes, state; char cur[56]; } install_progress_t;
int install_begin(void);
int install_step(void);
void install_progress(install_progress_t *p);
int install_boot(void);
#define DISK_PART_START     2048u
#define DISK_PART_MIN       32768u     /* 16 MiB */
int diskctl_plan(uint32_t *start, uint32_t *count);
int diskctl_write_mbr(void);
int diskctl_format(void);        /* DAY88 */
void *diskctl_target(void);      /* DAY89: 格式化后挂载好的目标卷 lmfs_fs_t*（没有则 NULL） */
#endif
