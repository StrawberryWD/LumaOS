/* user/lib/libluma.c - DAY71: libluma，第一批函数：putchar / fputc / puts / fputs / write / exit / strlen / strerror
 *
 * 全部建立在两个系统调用上：SYS_WRITE(2) 和 SYS_EXIT(1)，strerror 用 SYS_STRERROR(4)（Day 70）。
 * 编译选项见 tools/build_user.sh：-ffreestanding -nostdlib，所以这里不能调用任何主机 libc 函数。
 */
#include "../include/luma.h"

int errno;

/* 把内核的“负数 = -errno”翻译成 C 习惯：成功返回原值，失败返回 -1 并设置 errno */
static int ret_errno(int r)
{
    if (r < 0) {
        errno = -r;
        return -1;
    }
    return r;
}


/* DAY74: 文件系统调用的 C 封装（内核一侧见 kernel/syscall/fd.h） */
int open(const char *path, int flags)             { return ret_errno(luma_syscall3(SYS_OPEN, (int)path, flags, 0)); }
ssize_t read(int fd, void *buf, size_t len)       { return ret_errno(luma_syscall3(SYS_READ, fd, (int)buf, (int)len)); }
int close(int fd)                                 { return ret_errno(luma_syscall3(SYS_CLOSE, fd, 0, 0)); }
int lseek(int fd, int off, int whence)            { return ret_errno(luma_syscall3(SYS_LSEEK, fd, off, whence)); }

/* DAY75 */
int readdir(const char *path, unsigned index, dirent_t *out)
{ return ret_errno(luma_syscall3(SYS_READDIR, (int)path, (int)index, (int)out)); }
int stat(const char *path, stat_t *st)            { return ret_errno(luma_syscall3(SYS_STAT, (int)path, (int)st, 0)); }
int execv(const char *path, char *const argv[])
{ return ret_errno(luma_syscall3(SYS_EXECVE, (int)path, (int)argv, 0)); }
int fork(void)            { return ret_errno(luma_syscall3(SYS_FORK, 0, 0, 0)); }
int wait(int *status)     { return ret_errno(luma_syscall3(SYS_WAIT, (int)status, 0, 0)); }
int wait_nohang(int *status) { return ret_errno(luma_syscall3(SYS_WAIT, (int)status, 1, 0)); }   /* DAY78a：没有结束的子进程返回 0 */
int getpid(void)          { return ret_errno(luma_syscall3(SYS_GETPID, 0, 0, 0)); }
int termmode(int mode)    { return ret_errno(luma_syscall3(SYS_TERMMODE, mode, 0, 0)); }
int yield(void)           { return ret_errno(luma_syscall3(SYS_YIELD, 0, 0, 0)); }
char *getcwd(char *buf, size_t size)
{
    int r = luma_syscall3(SYS_GETCWD, (int)buf, (int)size, 0);
    if (r < 0) { errno = -r; return NULL; }
    return buf;
}

ssize_t write(int fd, const void *buf, size_t len)
{
    return ret_errno(luma_syscall3(SYS_WRITE, fd, (int)buf, (int)len));
}

int unlink(const char *path)                      { return ret_errno(luma_syscall3(SYS_UNLINK, (int)path, 0, 0)); }
/* ---- DAY77d: 用户窗口 ---- */
typedef struct { int op, a, b, c, d, e; char text[80]; } wdraw_t;
static int wdraw(int op, int a, int b, int c, int d, int e, const char *s)
{
    wdraw_t w; w.op = op; w.a = a; w.b = b; w.c = c; w.d = d; w.e = e;
    int i = 0;
    if (s) for (; s[i] && i < 79; i++) w.text[i] = s[i];
    w.text[i] = 0;
    return ret_errno(luma_syscall3(SYS_WIN_DRAW, (int)&w, 0, 0));
}
int win_open(const char *title, int *w, int *h)
{
    int sz[2]; sz[0] = *w; sz[1] = *h;
    int r = ret_errno(luma_syscall3(SYS_WIN_OPEN, (int)title, (int)sz, 0));
    if (r == 0) { *w = sz[0]; *h = sz[1]; }
    return r;
}
int win_close(void)                                { return ret_errno(luma_syscall3(SYS_WIN_CLOSE, 0, 0, 0)); }
int win_present(void)                              { return wdraw(0, 0, 0, 0, 0, 0, 0); }
int win_clear(int c)                               { return wdraw(1, c, 0, 0, 0, 0, 0); }
int win_rect(int x, int y, int w, int h, int c)    { return wdraw(2, x, y, w, h, c, 0); }
int win_frame(int x, int y, int w, int h, int c)   { return wdraw(3, x, y, w, h, c, 0); }
int win_line(int x0, int y0, int x1, int y1, int c){ return wdraw(4, x0, y0, x1, y1, c, 0); }
int win_pixel(int x, int y, int c)                 { return wdraw(5, x, y, 0, 0, c, 0); }
int win_text(int x, int y, int c, const char *s)   { return wdraw(6, x, y, 0, 0, c, s); }
int win_text14(int x, int y, int c, const char *s) { return wdraw(8, x, y, 0, 0, c, s); }   /* DAY102 */
int win_text24(int x, int y, int c, const char *s) { return wdraw(7, x, y, 0, 0, c, s); }   /* DAY95 */
int sysinfo(int what, char *buf, unsigned size) { return ret_errno(luma_syscall3(SYS_SYSINFO, what, (int)buf, (int)size)); }
int disk_info(int idx, luma_diskinfo_t *out)                        { return ret_errno(luma_syscall3(SYS_DISK_INFO, idx, (int)out, 0)); }
int disk_read(int idx, unsigned lba, unsigned count, void *buf)     { return ret_errno(luma_syscall4(SYS_DISK_READ, idx, (int)lba, (int)count, (int)buf)); }
int disk_write(int idx, unsigned lba, unsigned count, const void *buf) { return ret_errno(luma_syscall4(SYS_DISK_WRITE, idx, (int)lba, (int)count, (int)buf)); }
int setup_op(int op, void *arg) { return ret_errno(luma_syscall3(SYS_SETUP_OP, op, (int)arg, 0)); }
unsigned clock(void)                              { return (unsigned)luma_syscall3(SYS_CLOCK, 0, 0, 0); }
int win_event(luma_wevent_t *ev, int flags)        { return ret_errno(luma_syscall3(SYS_WIN_EVENT, (int)ev, flags, 0)); }

char *getenv(const char *name)
{
    static char buf[256];
    return ret_errno(luma_syscall3(SYS_GETENV, (int)name, (int)buf, (int)sizeof buf)) < 0 ? 0 : buf;
}
int setenv(const char *name, const char *value, int overwrite)
{
    if (!overwrite && getenv(name)) return 0;
    return ret_errno(luma_syscall3(SYS_SETENV, (int)name, (int)value, 0));
}
int unsetenv(const char *name)                    { return ret_errno(luma_syscall3(SYS_UNSETENV, (int)name, 0, 0)); }
int envat(unsigned i, char *buf, size_t size)     { return ret_errno(luma_syscall3(SYS_ENVAT, (int)i, (int)buf, (int)size)); }
int rmdir(const char *path)                       { return ret_errno(luma_syscall3(SYS_RMDIR, (int)path, 0, 0)); }
int mkdir(const char *path)                       { return ret_errno(luma_syscall3(SYS_MKDIR, (int)path, 0, 0)); }
int rename(const char *o, const char *n)          { return ret_errno(luma_syscall3(SYS_RENAME, (int)o, (int)n, 0)); }
int fsync(int fd)                                 { return ret_errno(luma_syscall3(SYS_FSYNC, fd, 0, 0)); }

/* 内核一次最多写 4096 字节并返回实际字节数（短写）；这里的辅助函数循环到写完或出错 */
int write_all(int fd, const char *s, size_t n)
{
    while (n) {
        int w = (int)write(fd, s, n);
        if (w < 0)
            return -1;
        if (w == 0) {                    /* 防止死循环：内核不应返回 0（n > 0），但别信任它 */
            errno = EIO;
            return -1;
        }
        s += w;
        n -= (size_t)w;
    }
    return 0;
}

int dputc(int c, int fd)
{
    unsigned char ch = (unsigned char)c;        /* C 标准：按 unsigned char 写出，返回值也是它 */
    if (write_all(fd, (const char *)&ch, 1) < 0)
        return EOF;
    return ch;
}

int putchar(int c)
{
    return dputc(c, STDOUT_FILENO);
}

int dputs(const char *s, int fd)
{
    if (write_all(fd, s, strlen(s)) < 0)
        return EOF;
    return 0;
}

int puts(const char *s)
{
    if (dputs(s, STDOUT_FILENO) == EOF)
        return EOF;
    if (putchar('\n') == EOF)
        return EOF;
    return 1;                                   /* 非负即成功（C 标准没有规定具体值） */
}

void exit(int code)
{
    luma_syscall1(SYS_EXIT, code);
    for (;;)                                    /* 内核不会让 SYS_EXIT 返回；万一返回也别跑进随机内存 */
        ;
}

const char *strerror(int errnum)
{
    static char buf[80];
    int n = luma_syscall3(SYS_STRERROR, errnum, (int)buf, (int)sizeof(buf));
    if (n < 0 && n != -ERANGE) {                /* 理论上不会发生；给一个固定的答案 */
        buf[0] = '?'; buf[1] = 0;
    }
    return buf;                                 /* ERANGE 时内核已写入截断后以 NUL 结尾的前 79 字节 */
}
