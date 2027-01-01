/* user/programs/setup.c - DAY86: `setup.sw` —— LumaOS 安装向导（Windows 95 风格，用户态 GUI 程序）。
 * 设计见 doc/installer-spec.md：欢迎 -> 许可协议 -> 选择磁盘 -> 确认 -> 安装中 -> 完成。
 * 只用窗口 API（win_*）和磁盘系统调用（disk_*），没有任何内核特权：写盘权限由内核按“是否从光盘启动”判断。
 *   setup.sw [--log FILE]   --log：把页面切换、选择写进 FILE（测试用，每行一条） */
#include "../include/luma.h"
#include "../include/uilang.h"

#define W 480
#define H 330
#define BANNER_W 120
#define BTN_W 75
#define BTN_H 23
#define BTN_Y (H - 32)

enum { P_WELCOME, P_LICENSE, P_DISK, P_CONFIRM, P_PROGRESS, P_DONE, P_COUNT };
static const char *page_title[P_COUNT] = {
    "Welcome to LumaOS Setup", "License Agreement", "Select the target disk",
    "Ready to install", "Installing LumaOS", "Setup is complete"
};

static const char *title_sc[P_COUNT] = { "欢迎使用 LumaOS 安装程序", "许可协议", "选择目标磁盘", "准备安装", "正在安装 LumaOS", "安装完成" };
static const char *title_tc[P_COUNT] = { "歡迎使用 LumaOS 安裝程式", "授權合約", "選擇目標磁碟", "準備安裝", "正在安裝 LumaOS", "安裝完成" };

static FILE *g_log;
static int g_page = P_WELCOME;
static int g_accept;                 /* 许可协议：已勾选 */
static int g_license_top;            /* 许可协议滚动位置（行） */
static int g_confirm_exit;           /* “退出安装程序？”确认框 */
static int g_quit;
static int g_disk = -1;              /* 选中的磁盘（-1 = 没有） */
static luma_diskinfo_t g_di;
static int g_have_disk;
/* ---- 安装引擎状态（Day 89）：阶段 0 探测(向导已做) 1 分区计划 2 格式化 3 复制 4 写引导（Day 90） ---- */
enum { ST_PENDING, ST_RUN, ST_OK, ST_FAIL };
#define N_STAGES 5
static const char *stage_name[N_STAGES] = { "Check the disk", "Plan the partition", "Format (LMFS)", "Copy system files", "Make the disk bootable" };
static const char *stage_sc[N_STAGES] = { "检查磁盘", "规划分区", "格式化 (LMFS)", "复制系统文件", "写入引导" };
static const char *stage_tc[N_STAGES] = { "檢查磁碟", "規劃分割區", "格式化 (LMFS)", "複製系統檔案", "寫入開機資訊" };
#define STAGE(i) tr(stage_name[i], stage_sc[i], stage_tc[i])
static int g_stage_st[N_STAGES];
static int g_inst;                   /* 1 = 安装进行中（主循环里每轮推进一小步） */
static int g_inst_stage;             /* 正在做的阶段 */
static int g_inst_failed;            /* 出错：显示错误和 [Retry] */
static int g_inst_err;               /* 出错时的 errno */
static setup_progress_t g_prog;
static int g_copy_started;
static int g_press = -1;             /* 正被按住的按钮 */
static int g_cb_down;                /* 许可协议复选框：鼠标在它上面按下了（松开时仍在上面才算点击，和按钮一致） */

typedef struct { int x, y, w, h; const char *label; int enabled; } btn_t;
enum { B_BACK, B_NEXT, B_CANCEL, B_YES, B_NO, B_RESCAN, B_COUNT };
static btn_t g_btn[B_COUNT];

static void logf(const char *what, int a)
{
    if (g_log) { fprintf(g_log, "%s %d\n", what, a); fflush(g_log); }
}

/* ---- Material 画法：圆角、扁平、强调色（和系统其余部分一致；流程仍是 Windows 95 式向导） ---- */
#define C_BG     WC_WIN_BODY
#define C_TEXT   WC_TEXT
#define C_TEXT2  WC_TEXT2
#define C_LINE   WC_PANEL_BORDER
#define C_ACC    WC_ACCENT
#define C_ACCDK  WC_BLUE
#define C_OFF    WC_TOGGLE_OFF
static void rrect(int x, int y, int w, int h, int c)          /* 半径约 3 的圆角实心矩形 */
{
    win_rect(x + 3, y, w - 6, h, c);
    win_rect(x + 1, y + 1, w - 2, h - 2, c);
    win_rect(x, y + 3, w, h - 6, c);
}
static void rframe(int x, int y, int w, int h, int line, int fill)   /* 圆角描边 + 填充 */
{
    rrect(x, y, w, h, line);
    rrect(x + 1, y + 1, w - 2, h - 2, fill);
}
#define LH (g_uilang ? 14 : 11)                    /* line pitch: the 14 px Chinese font needs more room */
static void bold(int x, int y, int c, const char *s) { ui_text(x, y, c, s); ui_text(x + 1, y, c, s); }
static void draw_btn(int id)
{
    btn_t *b = &g_btn[id];
    if (!b->w) return;
    int primary = (id == B_NEXT || id == B_YES);
    int pressed = (g_press == id) && b->enabled;
    int tw = text_units(b->label) * 8;
    int tx = b->x + (b->w - tw) / 2, ty = b->y + (b->h - 8) / 2;
    if (!b->enabled) {
        rrect(b->x, b->y, b->w, b->h, WC_TOGGLE_OFF);
        ui_text(tx, ty, C_BG, b->label);
    } else if (primary) {
        rrect(b->x + 1, b->y + 2, b->w - 2, b->h - 1, C_LINE);          /* 阴影 */
        rrect(b->x, b->y, b->w, b->h - 1 + (pressed ? 0 : 0), pressed ? C_ACCDK : C_ACC);
        ui_text(tx, ty, WC_WHITE, b->label);
    } else {
        rframe(b->x, b->y, b->w, b->h, pressed ? C_ACC : C_LINE, pressed ? C_LINE : C_BG);
        ui_text(tx, ty, C_ACC, b->label);
    }
}
static void set_btn(int id, int x, int y, int w, const char *label, int en)
{
    g_btn[id].x = x; g_btn[id].y = y; g_btn[id].w = w; g_btn[id].h = BTN_H; g_btn[id].label = label; g_btn[id].enabled = en;
}

/* bytes of the next wrapped line: at most `cols` 8 px units and 78 bytes, never inside a UTF-8 character */
static int wrap_len(const char *s, int cols)
{
    int n = 0, units = 0, last_sp = -1;
    while (s[n] && s[n] != '\n') {
        int b = 1;
        while (((unsigned char)s[n + b] & 0xC0) == 0x80) b++;
        int w = (unsigned char)s[n] < 0x80 ? 1 : 2;
        if (units + w > cols || n + b > 78) break;
        if (s[n] == ' ') last_sp = n;
        n += b; units += w;
    }
    if (s[n] && s[n] != '\n' && (unsigned char)s[n] < 0x80 && last_sp > 0) n = last_sp;
    if (!strncmp(s + n, "。", 3) || !strncmp(s + n, "，", 3)) {        /* never start a line with 。or ， */
        if (n > 0) do n--; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80);
    }
    return n;
}
/* 文字折行：在 x 起、最多 cols 个字符宽，返回用掉的行数 */
static int para(int x, int y, int cols, int color, const char *s)
{
    int lines = 0;
    char line[80];
    while (*s) {
        int n = wrap_len(s, cols);
        memcpy(line, s, (size_t)n); line[n] = 0;
        ui_text(x, y + lines * LH, color, line);
        lines++;
        s += n;
        if (*s == ' ' || *s == '\n') s++;
    }
    return lines;
}

static const char *license_en =
    "LUMAOS END USER LICENSE AGREEMENT\n"
    "\n"
    "LumaOS is a hobby operating system written from scratch. It is provided \"as is\", without warranty of any kind.\n"
    "\n"
    "1. You may use, copy and modify LumaOS for any purpose.\n"
    "\n"
    "2. Setup will ERASE the partition table of the disk you choose and create a new LumaOS system partition. Back up your data first.\n"
    "\n"
    "3. The authors are not liable for any data loss or damage caused by the use of this software.\n"
    "\n"
    "4. By clicking \"I accept\" you confirm that you have read and agree to these terms.\n";
static const char *license_sc =
    "LUMAOS 最终用户许可协议\n\nLumaOS 是一个从零编写的业余操作系统，按“原样”提供，不附带任何形式的担保。\n\n1. 你可以出于任何目的使用、复制和修改 LumaOS。\n\n2. 安装程序会清除所选磁盘的分区表，并创建新的系统分区。请先备份数据。\n\n3. 因使用本软件造成的任何数据丢失或损坏，作者概不负责。\n\n4. 点击“我接受”即表示你已阅读并同意以上条款。\n";
static const char *license_tc =
    "LUMAOS 使用者授權合約\n\nLumaOS 是一個從零編寫的業餘作業系統，依「現狀」提供，不附帶任何形式的擔保。\n\n1. 你可以為任何目的使用、複製和修改 LumaOS。\n\n2. 安裝程式會清除所選磁碟的分割表，並建立新的系統分割區。請先備份資料。\n\n3. 因使用本軟體造成的任何資料遺失或損壞，作者概不負責。\n\n4. 按一下「我接受」即表示你已閱讀並同意以上條款。\n";
#define license_text tr(license_en, license_sc, license_tc)
#define LIC_COLS 38
#define LIC_ROWS 12
#define LIC_VIS (g_uilang ? 9 : LIC_ROWS)     /* visible rows: 9 x 14 px fits the 12 x 11 px frame */
static int lic_lines(char out[][80], int max)
{
    int n = 0;
    const char *s = license_text;
    while (*s && n < max) {
        int k = wrap_len(s, LIC_COLS);
        memcpy(out[n], s, (size_t)k); out[n][k] = 0; n++;
        s += k;
        if (*s == ' ' || *s == '\n') s++;
    }
    return n;
}

static void goto_page(int p);
static void probe_disks(void)
{
    g_have_disk = (disk_info(0, &g_di) == 0);
    g_disk = g_have_disk ? 0 : -1;
    logf("disks", g_have_disk);
}

static void draw_content(void)
{
    int cx = BANNER_W + 14, cw = W - BANNER_W - 28;
    char buf[160];
    bold(cx, 14, C_TEXT, tr(page_title[g_page], title_sc[g_page], title_tc[g_page]));
    win_rect(cx, 28, cw, 1, C_LINE);
    switch (g_page) {
    case P_WELCOME:
        para(cx, 40, 40, C_TEXT,
             tr("This wizard installs LumaOS 5.0 on your hard disk.\n\n"
             "Setup will partition and format the disk you choose, copy the system files and make the disk bootable, so that LumaOS starts without this CD.\n\n"
             "It is recommended that you close all other programs before you continue.\n\n"
             "Click Next to continue, or Cancel to leave Setup.",
             "本向导会把 LumaOS 5.0 安装到你的硬盘上。\n\n安装程序将对所选磁盘分区并格式化，复制系统文件并写入引导，之后不需要光盘即可启动。\n\n建议先关闭其他程序。\n\n点击“下一步”继续，点击“取消”退出。",
             "本精靈會把 LumaOS 5.0 安裝到你的硬碟上。\n\n安裝程式將分割並格式化所選磁碟，複製系統檔案並寫入開機資訊，之後不需要光碟即可啟動。\n\n建議先關閉其他程式。\n\n按「下一步」繼續，按「取消」離開。"));
        break;
    case P_LICENSE: {
        static char L[40][80];
        int n = lic_lines(L, 40);
        int maxtop = n > LIC_VIS ? n - LIC_VIS : 0;
        if (g_license_top > maxtop) g_license_top = maxtop;
        if (g_license_top < 0) g_license_top = 0;
        rframe(cx, 36, cw, LIC_ROWS * 11 + 8, C_LINE, WC_WHITE);
        for (int i = 0; i < LIC_VIS && g_license_top + i < n; i++) ui_text(cx + 6, 40 + i * LH, C_TEXT, L[g_license_top + i]);
        if (maxtop) {                                    /* 滚动条滑块 */
            int th = (LIC_ROWS * 11 + 8) - 4;
            int sh = th * LIC_VIS / n, sy = 38 + (th - sh) * g_license_top / maxtop;
            rrect(cx + cw - 8, sy, 4, sh, C_OFF);
        }
        int by = 36 + LIC_ROWS * 11 + 20;
        if (g_accept) {
            rrect(cx, by, 14, 14, C_ACC);
            win_line(cx + 3, by + 7, cx + 6, by + 10, WC_WHITE); win_line(cx + 6, by + 10, cx + 11, by + 4, WC_WHITE);
            win_line(cx + 3, by + 8, cx + 6, by + 11, WC_WHITE); win_line(cx + 6, by + 11, cx + 11, by + 5, WC_WHITE);
        } else rframe(cx, by, 14, 14, C_TEXT2, WC_WHITE);
        ui_text(cx + 20, by + 3, C_TEXT, tr("I accept the terms of the agreement", "我接受协议中的条款", "我接受合約中的條款"));
        break; }
    case P_DISK:
        para(cx, 36, 40, C_TEXT, tr("Choose the hard disk where LumaOS will be installed.", "请选择安装 LumaOS 的硬盘。", "請選擇安裝 LumaOS 的硬碟。"));
        rframe(cx, 62, cw, 78, C_LINE, WC_WHITE);
        if (g_have_disk) {
            rrect(cx + 3, 65, cw - 6, 16, C_ACC);
            snprintf(buf, sizeof buf, tr("Disk 0: %.34s", "磁盘 0：%.34s", "磁碟 0：%.34s"), g_di.model);
            ui_text(cx + 9, 69, WC_WHITE, buf);
            snprintf(buf, sizeof buf, tr("Capacity: %u MB (%u sectors)", "容量：%u MB（%u 扇区）", "容量：%u MB（%u 磁區）"), g_di.sectors / 2048, g_di.sectors);
            ui_text(cx + 6, 84, C_TEXT, buf);
            if (g_di.flags & DISKINFO_F_MBR) {
                int np = 0;
                for (int i = 0; i < 4; i++) if (g_di.ptype[i]) {
                    snprintf(buf, sizeof buf, tr("Partition %d: type 0x%02x, %u MB%s", "分区 %d：类型 0x%02x，%u MB%s", "分割區 %d：類型 0x%02x，%u MB%s"), i + 1, g_di.ptype[i], g_di.psize[i] / 2048, g_di.pactive[i] ? tr(", active", "，活动", "，作用中") : "");
                    ui_text(cx + 6, 96 + np * LH, C_TEXT, buf); np++;
                }
                if (!np) ui_text(cx + 6, 96, C_TEXT, tr("Partition table is empty", "分区表为空", "分割表是空的"));
            } else ui_text(cx + 6, 96, C_TEXT, tr("No partition table (blank disk)", "没有分区表（空白磁盘）", "沒有分割表（空白磁碟）"));
        } else {
            ui_text(cx + 6, 70, WC_RED, tr("No hard disk was found.", "未找到硬盘。", "找不到硬碟。"));
            para(cx + 6, g_uilang ? 86 : 82, 38, C_TEXT, tr("Setup supports IDE (ATA) disks on the primary channel only. In VMware/VirtualBox add the virtual disk as IDE (not SCSI/SATA/NVMe), then click Rescan.", "安装程序只支持主通道上的 IDE 硬盘。请在虚拟机里添加 IDE 硬盘（不是 SCSI/SATA/NVMe），然后点击“重新扫描”。", "安裝程式只支援主通道上的 IDE 硬碟。請在虛擬機器裡加入 IDE 硬碟（不是 SCSI/SATA/NVMe），然後按「重新掃描」。"));
        }
        para(cx, 152, 40, WC_RED, tr("WARNING: everything on the selected disk will be erased.", "警告：所选磁盘上的数据将全部清除。", "警告：所選磁碟上的資料將全部清除。"));
        break;
    case P_CONFIRM:
        para(cx, 40, 40, C_TEXT, tr("Setup is ready to install LumaOS 5.0.\n\nClick Install to begin. Setup will:", "已准备好安装 LumaOS 5.0。\n点击“安装”开始：", "已準備好安裝 LumaOS 5.0。\n按「安裝」開始："));
        ui_text(cx + 8, 76,  C_TEXT, tr("1. create a LumaOS partition", "1. 创建 LumaOS 分区", "1. 建立 LumaOS 分割區"));
        ui_text(cx + 8, 76 + LH,  C_TEXT, tr("2. format it (LMFS)", "2. 格式化 (LMFS)", "2. 格式化 (LMFS)"));
        ui_text(cx + 8, 76 + 2 * LH,  C_TEXT, tr("3. copy the system files", "3. 复制系统文件", "3. 複製系統檔案"));
        ui_text(cx + 8, 76 + 3 * LH, C_TEXT, tr("4. make the disk bootable", "4. 写入引导", "4. 寫入開機資訊"));
        snprintf(buf, sizeof buf, tr("Target: Disk 0, %.20s, %u MB.", "目标：磁盘 0，%.20s，%u MB。", "目標：磁碟 0，%.20s，%u MB。"), g_di.model, g_di.sectors / 2048);
        para(cx, 130, 40, C_TEXT, buf);
        para(cx, 152, 40, WC_RED, tr("All data on this disk will be lost. Click Back to change your choice.", "该磁盘数据将全部丢失。点“上一步”可更改。", "該磁碟資料將全部遺失。按「上一步」可變更。"));
        break;
    case P_PROGRESS: {
        para(cx, 36, 40, C_TEXT, g_inst_failed ? tr("Setup could not finish.", "安装未能完成。", "安裝未能完成。") : tr("Please wait while Setup installs LumaOS.", "正在安装 LumaOS，请稍候。", "正在安裝 LumaOS，請稍候。"));
        for (int i = 0; i < N_STAGES; i++) {
            int y = 56 + i * 15, st = g_stage_st[i];
            if (st == ST_OK) { rrect(cx, y - 1, 11, 11, C_ACC); win_line(cx + 2, y + 4, cx + 4, y + 6, WC_WHITE); win_line(cx + 4, y + 6, cx + 8, y + 2, WC_WHITE); }
            else if (st == ST_RUN) { rrect(cx, y - 1, 11, 11, C_ACC); rrect(cx + 3, y + 2, 5, 5, WC_WHITE); }
            else if (st == ST_FAIL) { rrect(cx, y - 1, 11, 11, WC_RED); ui_text(cx + 2, y + 1, WC_WHITE, "x"); }
            else rframe(cx, y - 1, 11, 11, C_TEXT2, C_BG);
            ui_text(cx + 18, y, st == ST_PENDING ? C_TEXT2 : C_TEXT, STAGE(i));
        }
        int bw = cw, pct = 0;
        if (g_prog.total) pct = (int)(g_prog.done * 100 / g_prog.total);
        if (g_stage_st[N_STAGES - 1] == ST_OK) pct = 100;
        rframe(cx, 140, bw, 14, C_LINE, WC_WHITE);
        if (pct > 0) rrect(cx + 2, 142, (bw - 4) * pct / 100 < 6 ? 6 : (bw - 4) * pct / 100, 10, C_ACC);
        snprintf(buf, sizeof buf, "%d%%", pct);
        ui_text(cx + bw - 36, 160, C_TEXT2, buf);
        if (g_inst_failed) {
            snprintf(buf, sizeof buf, tr("Error %d while: %s", "错误 %d，步骤：%s", "錯誤 %d，步驟：%s"), g_inst_err, STAGE(g_inst_stage));
            para(cx, 160, 40, WC_RED, buf);
            para(cx, 182, 40, C_TEXT, tr("Nothing was made bootable. Click Retry to start the installation again, or Exit.", "尚未写入引导。点击“重试”重新安装，或“退出”。", "尚未寫入開機資訊。按「重試」重新安裝，或「離開」。"));
        } else if (g_inst_stage == 3 && g_prog.cur[0]) {
            snprintf(buf, sizeof buf, tr("Copying %.30s", "正在复制 %.30s", "正在複製 %.30s"), g_prog.cur);
            ui_text(cx, 160, C_TEXT, buf);
            snprintf(buf, sizeof buf, tr("%u of %u items, %u KB", "%u / %u 项，%u KB", "%u / %u 項，%u KB"), g_prog.done, g_prog.total, g_prog.bytes / 1024);
            ui_text(cx, 172, C_TEXT2, buf);
        }
        break; }
    case P_DONE:
        para(cx, 40, 40, C_TEXT, tr("LumaOS was installed and verified on your hard disk.\n\nRemove the installation CD, then click Finish to restart.", "LumaOS 已安装到硬盘并通过校验。\n\n请取出安装光盘，然后点击“完成”重启。", "LumaOS 已安裝到硬碟並通過驗證。\n\n請取出安裝光碟，然後按「完成」重新開機。"));
        break;
    }
}

static void layout(void)
{
    int bx = W - 3 * BTN_W - 8 * 3 - 4;
    for (int i = 0; i < B_COUNT; i++) g_btn[i].w = 0;
    int can_next = 1;
    const char *next = tr("Next >", "下一步 >", "下一步 >");
    switch (g_page) {
    case P_LICENSE: can_next = g_accept; break;
    case P_DISK:    can_next = g_have_disk; break;
    case P_CONFIRM: next = tr("Install", "安装", "安裝"); break;
    case P_DONE:    next = tr("Finish", "完成", "完成"); break;
    }
    if (g_page == P_PROGRESS) {
        if (g_inst_failed) { set_btn(B_NEXT, W - 2 * BTN_W - 20, BTN_Y, BTN_W, tr("Retry", "重试", "重試"), 1); set_btn(B_CANCEL, W - BTN_W - 12, BTN_Y, BTN_W, tr("Exit", "退出", "離開"), 1); }
        else set_btn(B_CANCEL, W - BTN_W - 12, BTN_Y, BTN_W, tr("Cancel", "取消", "取消"), 1);
    }
    else if (g_page == P_DONE) { set_btn(B_NEXT, W - BTN_W - 12, BTN_Y, BTN_W, next, 1); }
    else {
        set_btn(B_BACK, bx, BTN_Y, BTN_W, tr("< Back", "< 上一步", "< 上一步"), g_page > P_WELCOME);
        set_btn(B_NEXT, bx + BTN_W + 3, BTN_Y, BTN_W, next, can_next);
        set_btn(B_CANCEL, bx + 2 * BTN_W + 3 + 12, BTN_Y, BTN_W, tr("Cancel", "取消", "取消"), 1);
    }
    if (g_page == P_DISK) set_btn(B_RESCAN, BANNER_W + 14, 172, BTN_W, tr("Rescan", "重新扫描", "重新掃描"), 1);
    if (g_confirm_exit) {
        set_btn(B_YES, W / 2 - BTN_W - 6, 178, BTN_W, tr("Yes", "是", "是"), 1);
        set_btn(B_NO,  W / 2 + 6, 178, BTN_W, tr("No", "否", "否"), 1);
    }
}

static void draw_banner(void)
{
    win_rect(0, 0, BANNER_W, H - 42, C_ACC);
    bold(14, 20, WC_WHITE, "LumaOS");
    ui_text(14, 34, WC_WHITE, tr("Setup 5.0", "安装程序 5.0", "安裝程式 5.0"));
    win_rect(14, 50, 92, 1, WC_WHITE);
    static const char *steps_en[] = { "Welcome", "License", "Disk", "Confirm", "Install", "Finish" };
    static const char *steps_sc[] = { "欢迎", "许可", "磁盘", "确认", "安装", "完成" };
    static const char *steps_tc[] = { "歡迎", "授權", "磁碟", "確認", "安裝", "完成" };
    const char *const *steps = g_uilang == 2 ? steps_tc : g_uilang == 1 ? steps_sc : steps_en;
    for (int i = 0; i < P_COUNT; i++) {
        int y = 74 + i * 20, cur = (i == g_page);
        if (i < g_page) {                                   /* 完成：白圆 + 蓝色对勾 */
            rrect(12, y - 2, 12, 12, WC_WHITE);
            win_line(14, y + 3, 16, y + 5, C_ACC); win_line(16, y + 5, 21, y, C_ACC);
        } else if (cur) rrect(12, y - 2, 12, 12, WC_WHITE), rrect(15, y + 1, 6, 6, C_ACC);
        else rframe(12, y - 2, 12, 12, WC_WHITE, C_ACC);
        if (cur) bold(32, y, WC_WHITE, steps[i]); else ui_text(32, y, WC_WHITE, steps[i]);
    }
}

static void redraw(void)
{
    layout();
    win_clear(C_BG);
    draw_banner();
    draw_content();
    win_rect(BANNER_W, H - 42, W - BANNER_W, 1, C_LINE);
    for (int i = B_BACK; i <= B_RESCAN; i++) if (i != B_YES && i != B_NO) draw_btn(i);
    if (g_confirm_exit) {                                /* 模态确认框 */
        int bw = 260, bh = 90, bx = (W - bw) / 2, by = 128;
        rrect(bx - 2, by, bw + 4, bh + 4, C_TEXT2);
        rrect(bx, by, bw, bh, WC_WHITE);
        bold(bx + 14, by + 12, C_TEXT, tr("Exit Setup", "退出安装程序", "離開安裝程式"));
        ui_text(bx + 14, by + 30, C_TEXT2, tr("Setup is not complete.", "安装尚未完成。", "安裝尚未完成。"));
        ui_text(bx + 14, by + 30 + LH, C_TEXT2, tr("Exit without installing LumaOS?", "确定不安装就退出吗？", "確定不安裝就離開嗎？"));
        draw_btn(B_YES); draw_btn(B_NO);
    }
    win_present();
}

/* ---- 安装引擎：主循环每轮调用 inst_tick() 推进一小步（格式化是一次调用，复制是每轮一个文件）---- */
static void inst_fail(int err)
{
    g_inst = 0; g_inst_failed = 1; g_inst_err = err < 0 ? -err : err;
    g_stage_st[g_inst_stage] = ST_FAIL;
    logf("install_fail", g_inst_err);
}
static void start_install(int from_stage)
{
    for (int i = 0; i < N_STAGES; i++) g_stage_st[i] = i < from_stage ? ST_OK : ST_PENDING;
    g_stage_st[0] = ST_OK;                              /* 向导的选盘页已经探测过 */
    g_inst_stage = from_stage; g_stage_st[from_stage] = ST_RUN;
    g_inst = 1; g_inst_failed = 0; g_inst_err = 0; g_copy_started = 0;
    memset(&g_prog, 0, sizeof g_prog);
    logf("install_start", from_stage);
}
static void next_stage(void)
{
    g_stage_st[g_inst_stage] = ST_OK;
    logf("stage_done", g_inst_stage);
    if (++g_inst_stage < N_STAGES) g_stage_st[g_inst_stage] = ST_RUN;
}
static void inst_tick(void)
{
    int r;
    switch (g_inst_stage) {
    case 1: {                                            /* 分区计划（内核按磁盘容量算，不落盘） */
        unsigned pl[2];
        if ((r = setup_op(SETUP_OP_PLAN, pl)) < 0) { inst_fail(errno); return; }
        next_stage(); break; }
    case 2:                                              /* 格式化目标分区（一次调用，几秒钟） */
        if ((r = setup_op(SETUP_OP_FORMAT, 0)) < 0) { inst_fail(errno); return; }
        next_stage(); break;
    case 3:                                              /* 复制：每轮一个文件，条目之间重画进度条、响应取消 */
        if (!g_copy_started) {
            if ((r = setup_op(SETUP_OP_COPY_BEGIN, 0)) < 0) { inst_fail(errno); return; }
            g_copy_started = 1; break;
        }
        r = setup_op(SETUP_OP_COPY_STEP, 0);
        setup_op(SETUP_OP_PROGRESS, &g_prog);
        if (r < 0) { inst_fail(errno); return; }
        if (r == 0) next_stage();
        break;
    case 4:                                              /* 写引导：内核 -> loader -> 安装记录 -> 最后写 MBR（内核一次做完，阻塞） */
        if ((r = setup_op(SETUP_OP_BOOT, 0)) < 0) { inst_fail(errno); return; }
        next_stage(); break;
    default:
        g_inst = 0; logf("install_done", 1); goto_page(P_DONE); break;
    }
    if (g_inst_stage >= N_STAGES) { g_inst = 0; logf("install_done", 1); goto_page(P_DONE); }
}

static void goto_page(int p)
{
    g_page = p;
    g_press = -1;
    logf("page", p);
}

static void press_btn(int id)
{
    switch (id) {
    case B_BACK:   if (g_page > P_WELCOME) goto_page(g_page - 1); break;
    case B_NEXT:
        if (g_page == P_DONE) { logf("finish", 1); setup_op(SETUP_OP_REBOOT, 0); g_quit = 1; }
        else if (g_page == P_CONFIRM) { start_install(1); goto_page(P_PROGRESS); }
        else if (g_page == P_PROGRESS && g_inst_failed) start_install(1);
        else goto_page(g_page + 1);
        break;
    case B_CANCEL: g_confirm_exit = 1; logf("confirm_exit", 1); break;
    case B_YES:    logf("exit", 1); g_quit = 1; break;
    case B_NO:     g_confirm_exit = 0; logf("confirm_exit", 0); break;
    case B_RESCAN: probe_disks(); break;
    }
}

static int hit(int id, int x, int y)
{
    btn_t *b = &g_btn[id];
    return b->w && b->enabled && x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h;
}

/* 复选框点击区域：方框 + 文字，整行都能点（比 14 px 的方框好点得多） */
static int cb_hit(int x, int y)
{
    if (g_page != P_LICENSE || g_confirm_exit) return 0;
    int cx = BANNER_W + 14, by = 36 + LIC_ROWS * 11 + 20;
    return x >= cx - 2 && x < W - 14 && y >= by - 5 && y < by + 19;
}

static void key(int k)
{
    if (g_confirm_exit) {
        if (k == 'y' || k == 'Y' || k == '\r' || k == '\n') press_btn(B_YES);
        else if (k == 27 || k == 'n' || k == 'N') press_btn(B_NO);
        return;
    }
    if (k == 27) { press_btn(B_CANCEL); return; }
    if (k == '\r' || k == '\n') {
        if (g_btn[B_NEXT].w && g_btn[B_NEXT].enabled) press_btn(B_NEXT);
        return;
    }
    if (g_page == P_LICENSE) {
        if (k == ' ') { g_accept = !g_accept; logf("accept", g_accept); }
        else if (k == KEY_UP)   g_license_top--;
        else if (k == KEY_DOWN) g_license_top++;
    }
}

int main(int argc, char **argv)
{
    uilang_init();
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--log")) g_log = fopen(argv[i + 1], "w");
    int w = W, h = H;
    if (win_open("LumaOS Setup", &w, &h) != 0) {
        dprintf(STDERR_FILENO, "setup: needs the GUI (%s)\n", strerror(errno));
        return 1;
    }
    probe_disks();
    logf("page", g_page);
    redraw();
    luma_wevent_t ev;
    while (!g_quit && win_event(&ev, WIN_TIMEOUT(g_inst ? 1 : 100)) >= 0) {
        if (g_inst && !g_confirm_exit) { inst_tick(); redraw(); }
        if (ev.type == WE_CLOSE) { if (!g_confirm_exit) { g_confirm_exit = 1; logf("confirm_exit", 1); } }
        else if (ev.type == WE_KEY) key(ev.a);
        else if (ev.type == WE_WHEEL && g_page == P_LICENSE && !g_confirm_exit) g_license_top -= ev.c * 2;
        else if (ev.type == WE_MOUSE_DOWN && ev.c == 1) {
            layout();
            g_press = -1;
            for (int i = 0; i < B_COUNT; i++) {
                int modal_ok = !g_confirm_exit || i == B_YES || i == B_NO;
                if (modal_ok && hit(i, ev.a, ev.b)) { g_press = i; break; }
            }
            g_cb_down = (g_press < 0 && cb_hit(ev.a, ev.b));
        } else if (ev.type == WE_MOUSE_UP) {
            int p = g_press;
            g_press = -1;
            if (p >= 0 && hit(p, ev.a, ev.b)) press_btn(p);
            else if (g_cb_down && cb_hit(ev.a, ev.b)) { g_accept = !g_accept; logf("accept", g_accept); }   /* 松开时才切换：按住/重复的按下事件不会反复翻转 */
            g_cb_down = 0;
        } else if (ev.type == WE_MOUSE_MOVE) {
            if (!(ev.c & 1)) { g_press = -1; g_cb_down = 0; }
            if (g_press < 0) continue;                    /* 单纯移动鼠标：不重画，免得闪 */
        } else if (ev.type == WE_NONE) continue;          /* 轮询超时：没有变化 */
        if (!g_quit) redraw();
    }
    win_close();
    if (g_log) fclose(g_log);
    return 0;
}
