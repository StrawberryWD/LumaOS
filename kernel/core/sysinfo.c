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
#include "../lib/string.h"
#include "../lib/font24.h"   /* DAY102: font24_charset() */
#include "../lib/i18n.h"     /* DAY102: ui_is_zh() */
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

/* DAY102: the text follows the GUI language (`ui en|zh`, Settings -> Language): English, or Chinese in the active charset
 * (zh-CN Simplified / zh-TW Traditional, see `lang`).  Chinese lines are kept under 79 bytes (win_text14 limit); columns are
 * aligned with ASCII spaces (the 14 px font: ASCII 8 px, Chinese 16 px). */
static const char *L(const char *en, const char *sc, const char *tc)
{
    if (!ui_is_zh()) return en;
    return !strcmp(font24_charset(), "zh-TW") ? tc : sc;
}

static void gen_version(out_t *o)
{
    put(o, "%s\n", LUMAOS_FULLNAME);
    put(o, "\n");
    put(o, L("UI        %s\n", "界面\t%s\n", "介面\t%s\n"), LUMAOS_UI);
    put(o, L("Arch      i386 32-bit protected mode\n", "架构\ti386 32 位保护模式\n", "架構\ti386 32 位元保護模式\n"));
    put(o, L("Display   %s\n", "显示\t%s\n", "顯示\t%s\n"), vga_gfx_backend_name());
    put(o, L("Boot      %s\n", "启动\t%s\n", "啟動\t%s\n"), boot_media_name());
    put(o, L("Memory    kernel 0x00010000, GUI buffer 0x00300000,\n", "内存\t内核 0x00010000\n\tGUI 缓冲 0x00300000\n", "記憶體\t核心 0x00010000\n\tGUI 緩衝 0x00300000\n"));
    put(o, L("          font arena 0x00800000-0x00B00000,\n", "\t字库区 0x00800000-0x00B00000\n", "\t字庫區 0x00800000-0x00B00000\n"));
    put(o, L("          user frames 0x00B00000-0x01000000 (%u frames)\n", "\t用户页框 0x00B00000 起\n\t共 %u 个\n", "\t使用者頁框 0x00B00000 起\n\t共 %u 個\n"), (unsigned)pmm_total());
    put(o, L("Frames    %u free\n", "页框\t空闲 %u 个\n", "頁框\t空閒 %u 個\n"), (unsigned)pmm_free_count());
    put(o, L("Uptime    %u s\n", "运行时间\t%u 秒\n", "運行時間\t%u 秒\n"), (unsigned)(clock_ms() / 1000));
    put(o, L("Compiler  GCC -m32 -O2 -ffreestanding\n", "编译器\tGCC -m32 -O2 -ffreestanding\n", "編譯器\tGCC -m32 -O2 -ffreestanding\n"));
    put(o, L("Syscalls  int 0x80, ABI %d\n", "系统调用\tint 0x80，ABI %d\n", "系統呼叫\tint 0x80，ABI %d\n"), (int)LUMA_SYSCALL_ABI_VERSION);
}

static void gen_info(out_t *o)
{
    put(o, "%s\n", LUMAOS_FULLNAME);
    put(o, L("A hobby x86 OS, written from scratch.\n\n", "一个从零开始写的业余 x86 操作系统。\n\n", "一個從零開始寫的業餘 x86 作業系統。\n\n"));
    put(o, L("Machine\n", "本机\n", "本機\n"));
    put(o, L("  Screen   %s\n", "  显示\t%s\n", "  顯示\t%s\n"), vga_gfx_backend_name());
    put(o, L("  Boot     %s\n", "  启动\t%s\n", "  啟動\t%s\n"), boot_media_name());
    put(o, L("  Frames   %u of %u free\n\n", "  页框\t空闲 %u / 共 %u\n\n", "  頁框\t空閒 %u / 共 %u\n\n"), (unsigned)pmm_free_count(), (unsigned)pmm_total());
    put(o, L("What is inside\n", "内含\n", "內含\n"));
    put(o, L("  * Material-style GUI: top bar, dock (left / bottom /\n", "  * Material 风格桌面：顶栏、停靠栏（左 / 下 /\n", "  * Material 風格桌面：頂欄、停靠列（左 / 下 /\n"));
    put(o, L("    right / hidden, see Settings), z-ordered windows\n", "    右 / 隐藏，见“设置”）、有层次的窗口\n", "    右 / 隱藏，見「設定」）、有層次的視窗\n"));
    put(o, L("  * Terminal and shell, with PATH and variables\n", "  * 终端和 shell，支持 PATH 与变量\n", "  * 終端機和 shell，支援 PATH 與變數\n"));
    put(o, L("  * Ring 3 programs (.sw ELF32), int 0x80 syscalls,\n", "  * Ring 3 程序（.sw，ELF32）、int 0x80 系统调用、\n", "  * Ring 3 程式（.sw，ELF32）、int 0x80 系統呼叫、\n"));
    put(o, L("    fork / exec / wait, a window API: several\n    program windows open at once\n", "    fork / exec / wait，以及窗口 API：\n    可同时打开多个程序窗口\n", "    fork / exec / wait，以及視窗 API：\n    可同時開啟多個程式視窗\n"));
    put(o, L("  * LMFS, FAT12/16/32, ISO9660 + El Torito\n", "  * LMFS、FAT12/16/32、ISO9660 + El Torito\n", "  * LMFS、FAT12/16/32、ISO9660 + El Torito\n"));
    put(o, L("  * PS/2 keyboard and mouse, ACPI power control\n\n", "  * PS/2 键盘和鼠标、ACPI 电源控制\n\n", "  * PS/2 鍵盤和滑鼠、ACPI 電源控制\n\n"));
    put(o, L("Where programs live\n", "程序存放位置\n", "程式存放位置\n"));
    put(o, L("  System/Sys\tls cat cp rm mkdir ... (coreutils)\n", "  System/Sys\tls cat cp rm mkdir ...（基础命令）\n", "  System/Sys\tls cat cp rm mkdir ...（基礎命令）\n"));
    put(o, L("  System/SysApp\texplorer, textpad, help, version, info\n", "  System/SysApp\texplorer、textpad、help、version、info\n", "  System/SysApp\texplorer、textpad、help、version、info\n"));
    put(o, L("  Public/App     other programs\n\n", "  Public/App\t其他程序\n\n", "  Public/App\t其他程式\n\n"));
    put(o, L("Keys\n", "按键\n", "按鍵\n"));
    put(o, L("  Ctrl+T  open the Terminal      Ctrl+C  stop a program\n\n", "  Ctrl+T\t打开终端      Ctrl+C  停止程序\n\n", "  Ctrl+T\t開啟終端機    Ctrl+C  停止程式\n\n"));
    put(o, "(c) %s %s\n", LUMAOS_NAME, LUMAOS_YEARS);
}

/* DAY102: Chinese descriptions of the shell commands (English ones live next to the commands); unknown names fall back to English */
static const struct { const char *name, *sc, *tc; } cmd_zh[] = {
    { "help",       "显示可用命令",                          "顯示可用命令" },
    { "clear",      "清空终端屏幕",                          "清空終端機畫面" },
    { "version",    "显示系统版本",                          "顯示系統版本" },
    { "color",      "更改文字颜色 (0-15)",                   "更改文字顏色 (0-15)" },
    { "shutdown",   "关机",                                  "關機" },
    { "reboot",     "重启",                                  "重新啟動" },
    { "write",      "写入文件内容（经 VFS）",                "寫入檔案內容（經 VFS）" },
    { "cd",         "切换目录 (cd <路径>, cd .., cd -, cd)", "切換目錄 (cd <路徑>, cd .., cd -, cd)" },
    { "set",        "显示/设置环境变量 (set NAME=VALUE)",    "顯示/設定環境變數 (set NAME=VALUE)" },
    { "unset",      "删除环境变量",                          "刪除環境變數" },
    { "pwd",        "显示当前目录",                          "顯示目前目錄" },
    { "term",       "打开新的终端窗口 (GUI)",                "開啟新的終端機視窗 (GUI)" },
    { "elfinfo",    "显示文件的 ELF32 头",                   "顯示檔案的 ELF32 標頭" },
    { "elfload",    "校验 ELF32 并显示加载计划",             "驗證 ELF32 並顯示載入計畫" },
    { "elfmap",     "把 ELF32 的段加载进内存",               "把 ELF32 的段載入記憶體" },
    { "elfrun",     "加载并执行 ELF32 (.sw) 程序",           "載入並執行 ELF32 (.sw) 程式" },
    { "run",        "运行 .sw 程序",                         "執行 .sw 程式" },
    { "sysstat",    "显示/测试 int 0x80 系统调用通道",       "顯示/測試 int 0x80 系統呼叫通道" },
    { "resolution", "显示/切换分辨率与混合池",               "顯示/切換解析度與混合池" },
    { "mounts",     "列出 VFS 挂载表",                       "列出 VFS 掛載表" },
    { "cdinfo",     "启动介质、启动信息与光驱",              "啟動媒體、啟動資訊與光碟機" },
    { "font",       "显示字体来源",                          "顯示字型來源" },
    { "lang",       "中文字库：lang | lang zh-CN | lang zh-TW", "中文字庫：lang | lang zh-CN | lang zh-TW" },
    { "zhtext",     "输出中文示例文字（终端字体测试）",      "輸出中文範例文字（終端機字型測試）" },
    { "ui",         "界面文字：ui en|zh，ui hidpi on|off",   "介面文字：ui en|zh，ui hidpi on|off" },
    { "glyph",      "导出 24 点阵字形：glyph A | glyph U+4E2D", "匯出 24 點陣字形：glyph A | glyph U+4E2D" },
    { "fstress",    "文件系统压力测试（创建/写/读/校验）",   "檔案系統壓力測試（建立/寫/讀/驗證）" },
    { "fatcache",   "显示/切换 FAT 表扇区缓存",              "顯示/切換 FAT 表磁區快取" },
    { "fatbench",   "缓存关/开两种情况下的 FAT 读取基准",    "快取關/開兩種情況下的 FAT 讀取基準" },
    { "lmfsbench",  "LMFS 位图分配器：旧版对比快速版 + 检查", "LMFS 位圖分配器：舊版對比快速版 + 檢查" },
    { "fsck",       "检查卷是否一致（只读）",                "檢查磁碟區是否一致（唯讀）" },
    { "soak",       "长时间 创建/写/校验/删除 循环",         "長時間 建立/寫/驗證/刪除 迴圈" },
    { "gfxstat",    "显示刷新统计（每帧写入行数）",          "顯示更新統計（每幀寫入行數）" },
    { "errno",      "查询统一错误码 (errno [n|NAME|-t])",    "查詢統一錯誤碼 (errno [n|NAME|-t])" },
    { "df",         "显示卷容量与剩余空间",                  "顯示磁碟區容量與剩餘空間" },
    { "config",     "显示从光盘读到的配置",                  "顯示從光碟讀到的設定" },
    { "pginfo",     "显示/测试内核页表（分页）",             "顯示/測試核心頁表（分頁）" },
};

static const char *cmd_desc(const char *name, const char *en)
{
    if (!ui_is_zh()) return en;
    int tc = !strcmp(font24_charset(), "zh-TW");
    for (unsigned i = 0; i < sizeof cmd_zh / sizeof cmd_zh[0]; i++)
        if (!strcmp(cmd_zh[i].name, name)) return tc ? cmd_zh[i].tc : cmd_zh[i].sc;
    return en;
}

static void gen_help(out_t *o)
{
    put(o, L("LumaOS commands\n\n", "LumaOS 命令\n\n", "LumaOS 命令\n\n"));
    for (int i = 0; i < cmd_count; i++) {
        int pad = 11 - (int)strlen(cmd_table[i].name);
        put(o, "  %s", cmd_table[i].name);
        if (ui_is_zh()) put(o, "\t");                      /* DAY102: proportional ASCII -> textview aligns the column */
        else for (int s = 0; s < pad; s++) put(o, " ");
        put(o, "%s\n", cmd_desc(cmd_table[i].name, cmd_table[i].description));
    }
    put(o, L("\nPrograms\n", "\n程序\n", "\n程式\n"));
    put(o, L("  Any other word runs NAME.sw, found in the current\n", "  其他任何词都会运行 NAME.sw，先在当前目录找，\n", "  其他任何詞都會執行 NAME.sw，先在目前目錄找，\n"));
    put(o, L("  directory and then in PATH (System/Sys, System/SysApp,\n", "  再按 PATH 找（System/Sys、System/SysApp、\n", "  再依 PATH 找（System/Sys、System/SysApp、\n"));
    put(o, L("  Public/App): ls cat cp rename rm mkdir rmdir create\n", "  Public/App）：ls cat cp rename rm mkdir rmdir create\n", "  Public/App）：ls cat cp rename rm mkdir rmdir create\n"));
    put(o, L("  echo head wc explorer textpad ...\n", "  echo head wc explorer textpad ...\n", "  echo head wc explorer textpad ...\n"));
    put(o, L("\nShell\n", "\nShell\n", "\nShell\n"));
    put(o, L("  set NAME=VALUE, then $NAME in a command line\n", "  set NAME=VALUE，之后在命令行里用 $NAME\n", "  set NAME=VALUE，之後在命令列裡用 $NAME\n"));
    put(o, L("  UP / DOWN = history      Ctrl+C = stop a program\n", "  上 / 下 = 历史命令      Ctrl+C = 停止程序\n", "  上 / 下 = 歷史命令      Ctrl+C = 停止程式\n"));
    put(o, L("\nDesktop\n", "\n桌面\n", "\n桌面\n"));
    put(o, L("  Ctrl+T = Terminal.  The dock can sit left, bottom,\n", "  Ctrl+T = 终端。停靠栏可放在左、下、右，\n", "  Ctrl+T = 終端機。停靠列可放在左、下、右，\n"));
    put(o, L("  right or be hidden: Settings -> Dock.\n", "  也可隐藏：设置 -> 停靠栏。\n", "  也可隱藏：設定 -> 停靠列。\n"));
    put(o, L("  Double-click a file in Files to open it.\n", "  在“文件”里双击文件即可打开。\n", "  在「檔案」裡雙擊檔案即可開啟。\n"));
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
    case 3: put(&o, L("en", "zh-CN", "zh-TW")); break;      /* Period 1: the UI language, for user programs (uilang.h) */
    default: return -1;
    }
    return (int)o.n;
}
