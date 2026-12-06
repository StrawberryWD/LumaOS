/* user/programs/disks.c - DAY86: `disks.sw` —— 列出硬盘（容量、型号、MBR 分区），安装器的“探测”阶段就是它的 GUI 版。
 *   disks                  列表
 *   disks -r LBA           读一个扇区，显示前 16 字节和后 2 字节
 *   disks -p               显示安装器的分区计划（起点 2048，大小 = 总扇区 - 2048）
 *   disks -m --force       写 MBR：光盘上的引导代码 + 类型 0x4C 的 Active 分区（只有 Live 模式）
 *   disks -f --force       格式化计划中的分区为 LMFS（挂载 + fsck，只有 Live 模式）
 *   disks -c --force       把系统复制到已格式化的目标卷（逐个文件读回比对，打印进度）
 *   disks -b --force       写引导：内核 -> loader -> 安装记录 -> 最后 MBR（复制成功之后才允许；之后拔掉光盘就能从硬盘启动）
 *   disks -w LBA BYTE --force   把一个扇区填成 BYTE（只有光盘启动的 Live 模式允许，否则 EPERM；测试用） */
#include "../include/luma.h"

static unsigned num(const char *s)
{
    unsigned v = 0;
    for (; *s >= '0' && *s <= '9'; s++) v = v * 10 + (unsigned)(*s - '0');
    return v;
}

static unsigned char sec[512];

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "-r")) {
        int r = disk_read(0, num(argv[2]), 1, sec);
        if (r < 0) { printf("disks: read failed (%d)\n", errno); return 1; }
        printf("LBA %u:", num(argv[2]));
        for (int i = 0; i < 16; i++) printf(" %02x", sec[i]);
        printf(" ... %02x %02x\n", sec[510], sec[511]);
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "-w") && !strcmp(argv[4], "--force")) {
        memset(sec, (int)num(argv[3]), sizeof sec);
        int r = disk_write(0, num(argv[2]), 1, sec);
        if (r < 0) { printf("disks: write failed (errno %d)\n", errno); return 1; }
        printf("wrote LBA %u\n", num(argv[2]));
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "-p")) {
        unsigned pl[2];
        if (setup_op(SETUP_OP_PLAN, pl) < 0) { printf("disks: no plan (errno %d)\n", errno); return 1; }
        printf("plan: partition start %u size %u (%u MB)\n", pl[0], pl[1], pl[1] / 2048);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "-m") && !strcmp(argv[2], "--force")) {
        if (setup_op(SETUP_OP_WRITE_MBR, 0) < 0) { printf("disks: write MBR failed (errno %d)\n", errno); return 1; }
        printf("MBR written\n");
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "-f") && !strcmp(argv[2], "--force")) {
        if (setup_op(SETUP_OP_FORMAT, 0) < 0) { printf("disks: format failed (errno %d)\n", errno); return 1; }
        printf("formatted: LMFS ok\n");
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "-c") && !strcmp(argv[2], "--force")) {
        int total = setup_op(SETUP_OP_COPY_BEGIN, 0);
        if (total < 0) { printf("disks: copy failed to start (errno %d)\n", errno); return 1; }
        setup_progress_t p;
        int r;
        while ((r = setup_op(SETUP_OP_COPY_STEP, 0)) > 0) {
            setup_op(SETUP_OP_PROGRESS, &p);
            if (p.done % 10 == 0) printf("  %u/%u %s\n", p.done, p.total, p.cur);
        }
        setup_op(SETUP_OP_PROGRESS, &p);
        if (r < 0) { printf("disks: copy FAILED at '%s' (errno %d)\n", p.cur, errno); return 1; }
        printf("copied %u items, %u bytes, verified\n", p.total, p.bytes);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "-b") && !strcmp(argv[2], "--force")) {
        if (setup_op(SETUP_OP_BOOT, 0) < 0) { printf("disks: boot write failed (errno %d)\n", errno); return 1; }
        printf("boot written: kernel, loader, record, MBR\n");
        return 0;
    }
    luma_diskinfo_t d;
    if (disk_info(0, &d) < 0) { printf("No disk found.\n"); return 1; }
    printf("Disk 0: %s, %u sectors (%u MB)\n", d.model, d.sectors, d.sectors / 2048);
    if (!(d.flags & DISKINFO_F_MBR)) { printf("  no partition table\n"); return 0; }
    for (int i = 0; i < 4; i++)
        if (d.ptype[i])
            printf("  part %d: type 0x%02x start %u size %u%s\n", i + 1, d.ptype[i], d.pstart[i], d.psize[i], d.pactive[i] ? " active" : "");
    return 0;
}
