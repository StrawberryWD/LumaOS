/* kernel/core/sysinfo.c - DAY77f: 把 version / info(about) / help 的文字生成到一块缓冲里。
 * 为什么：这三个原来是终端命令 / 内核画的小窗口，各写各的、文字容易过时。现在只有这一份文字来源：
 *   SYS_SYSINFO(what, buf, size) 把文字拷给用户程序，help.sw / version.sw / info.sw 在窗口里显示它（文本模式则打印到 stdout）。
 * 数字都是运行时读出来的（后端、分辨率、启动介质、帧池、运行时间），不再写死。 */
#include "kernel.h"
#include "version.h"
#include "bootinfo.h"
#include "sysinfo.h"
#include "../gui/gui.h"
#include "../shell/shell.h"
#include "../mm/pmm.h"
#include "clock.h"
#include "../lib/printf.h"
#include "../syscall/syscall.h"

typedef struct { char *b; size_t cap, n; } out_t;
static void put(out_t *o, const char *fmt, ...)
{
    char tmp[200];                                   /* 没有 vsnprintf：每行先格式化到临时缓冲再拷贝（行都很短） */
    va_list ap; va_start(ap, fmt);
    vsprintf(tmp, fmt, ap);
    va_end(ap);
    for (const char *q = tmp; *q && o->n + 1 < o->cap; q++) o->b[o->n++] = *q;
    o->b[o->n] = 0;
}

static void gen_version(out_t *o)
{
    put(o, "%s\n", LUMAOS_FULLNAME);
    put(o, "\n");
    put(o, "UI        %s\n", LUMAOS_UI);
    put(o, "Arch      i386 32-bit protected mode\n");
    put(o, "Display   %s\n", vga_gfx_backend_name());
    put(o, "Boot      %s\n", boot_media_name());
    put(o, "Memory    kernel 0x00010000, GUI buffer 0x00300000,\n");
    put(o, "          font arena 0x00800000-0x008A8000,\n");
    put(o, "          user frames 0x008A8000-0x01000000 (%u frames)\n", (unsigned)pmm_total());
    put(o, "Frames    %u free\n", (unsigned)pmm_free_count());
    put(o, "Uptime    %u s\n", (unsigned)(clock_ms() / 1000));
    put(o, "Compiler  GCC -m32 -O2 -ffreestanding\n");
    put(o, "Syscalls  int 0x80, ABI %d\n", (int)LUMA_SYSCALL_ABI_VERSION);
}

static void gen_info(out_t *o)
{
    put(o, "%s\n", LUMAOS_FULLNAME);
    put(o, "A hobby x86 OS, written from scratch.\n\n");
    put(o, "Machine\n");
    put(o, "  Screen   %s\n", vga_gfx_backend_name());
    put(o, "  Boot     %s\n", boot_media_name());
    put(o, "  Frames   %u of %u free\n\n", (unsigned)pmm_free_count(), (unsigned)pmm_total());
    put(o, "What is inside\n");
    put(o, "  * Material-style GUI: top bar, dock (left / bottom /\n");
    put(o, "    right / hidden, see Settings), z-ordered windows\n");
    put(o, "  * Terminal and shell, with PATH and variables\n");
    put(o, "  * Ring 3 programs (.sw ELF32), int 0x80 syscalls,\n");
    put(o, "    fork / exec / wait, a window API: several\n    program windows open at once\n");
    put(o, "  * LMFS, FAT12/16/32, ISO9660 + El Torito\n");
    put(o, "  * PS/2 keyboard and mouse, ACPI power control\n\n");
    put(o, "Where programs live\n");
    put(o, "  System/Sys     ls cat cp rm mkdir ... (coreutils)\n");
    put(o, "  System/SysApp  explorer, textpad, help, version, info\n");
    put(o, "  Public/App     other programs\n\n");
    put(o, "Keys\n");
    put(o, "  Ctrl+T  open the Terminal      Ctrl+C  stop a program\n\n");
    put(o, "(c) %s %s\n", LUMAOS_NAME, LUMAOS_YEARS);
}

static void gen_help(out_t *o)
{
    put(o, "LumaOS commands\n\n");
    for (int i = 0; i < cmd_count; i++) {
        int pad = 11 - (int)strlen(cmd_table[i].name);
        put(o, "  %s", cmd_table[i].name);
        for (int s = 0; s < pad; s++) put(o, " ");
        put(o, "%s\n", cmd_table[i].description);
    }
    put(o, "\nPrograms\n");
    put(o, "  Any other word runs NAME.sw, found in the current\n");
    put(o, "  directory and then in PATH (System/Sys, System/SysApp,\n");
    put(o, "  Public/App): ls cat cp rename rm mkdir rmdir create\n");
    put(o, "  echo head wc explorer textpad ...\n");
    put(o, "\nShell\n");
    put(o, "  set NAME=VALUE, then $NAME in a command line\n");
    put(o, "  UP / DOWN = history      Ctrl+C = stop a program\n");
    put(o, "\nDesktop\n");
    put(o, "  Ctrl+T = Terminal.  The dock can sit left, bottom,\n");
    put(o, "  right or be hidden: Settings -> Dock.\n");
    put(o, "  Double-click a file in Files to open it.\n");
}

int sysinfo_text(int what, char *buf, size_t size)
{
    if (!size) return 0;
    out_t o = { buf, size, 0 };
    buf[0] = 0;
    switch (what) {
    case SYSINFO_VERSION: gen_version(&o); break;
    case SYSINFO_INFO:    gen_info(&o);    break;
    case SYSINFO_HELP:    gen_help(&o);    break;
    default: return -1;
    }
    return (int)o.n;
}
