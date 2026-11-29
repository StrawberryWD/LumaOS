/* user/programs/winhello.c - DAY77d: 用户窗口示例 / 测试程序
 *   winhello.sw [logfile]
 * 开一个 320×200 的窗口，画标题、色块、一条线；鼠标点哪里就在哪里画一个小方块并显示坐标，按键就把字符显示出来，
 * 滚轮改变色条，点标题栏的 [x] 退出。每个事件同时记一行到 logfile（默认不记），测试用它核对事件是否送对。
 * 窗口可以拖动、最大化、最小化——这些由 GUI 管，程序什么都不用做。 */
#include "../include/luma.h"

static FILE *g_log;

static void logf(const char *what, int a, int b, int c)
{
    if (g_log) fprintf(g_log, "%s %d %d %d\n", what, a, b, c);
}

int main(int argc, char **argv)
{
    int w = 320, h = 200;
    if (argc > 1) {
        g_log = fopen(argv[1], "w");
        if (!g_log) { dprintf(STDERR_FILENO, "winhello: %s: %s\n", argv[1], strerror(errno)); return 1; }
    }
    if (win_open("Hello from user space", &w, &h) != 0) {
        dprintf(STDERR_FILENO, "winhello: cannot open a window: %s\n", strerror(errno));
        return 1;
    }
    logf("open", w, h, 0);
    win_clear(WC_WIN_BODY);
    win_text(8, 8, WC_TEXT, "Hello from user space!");
    win_rect(8, 24, 100, 12, WC_BLUE);
    win_rect(112, 24, 100, 12, WC_GREEN);
    win_rect(216, 24, 96, 12, WC_RED);
    win_frame(4, 4, w - 8, h - 8, WC_PANEL_BORDER);
    win_line(8, 44, w - 8, 44, WC_DGRAY);
    win_text(8, 52, WC_TEXT2, "click, type, scroll, or close me");
    win_present();

    int level = 0;
    char keys[24]; int nk = 0; keys[0] = 0;
    luma_wevent_t ev;
    while (win_event(&ev, 0) == 1) {
        char msg[48];
        if (ev.type == WE_CLOSE) { logf("close", 0, 0, 0); break; }
        if (ev.type == WE_MOUSE_DOWN) {
            logf("down", ev.a, ev.b, ev.c);
            logf("clicks", ev.d, 0, 0);
            win_rect(ev.a - 3, ev.b - 3, 7, 7, WC_YELLOW);
            win_rect(8, 70, w - 16, 10, WC_WIN_BODY);
            snprintf(msg, sizeof msg, "click %d,%d btn=%d", ev.a, ev.b, ev.c);
            win_text(8, 70, WC_TEXT, msg);
        } else if (ev.type == WE_MOUSE_UP) {
            logf("up", ev.a, ev.b, ev.c);
        } else if (ev.type == WE_MOUSE_MOVE) {
            if (ev.c) { logf("drag", ev.a, ev.b, ev.c); win_pixel(ev.a, ev.b, WC_LRED); }
        } else if (ev.type == WE_WHEEL) {
            logf("wheel", ev.a, ev.b, ev.c);
            level += ev.c; if (level < 0) level = 0; if (level > 8) level = 8;
            win_rect(8, 90, w - 16, 12, WC_WIN_BODY);
            win_rect(8, 90, level * 30, 12, WC_LCYAN);
        } else if (ev.type == WE_KEY) {
            logf("key", ev.a, 0, 0);
            if (nk < 20 && ev.a >= 32 && ev.a < 127) { keys[nk++] = (char)ev.a; keys[nk] = 0; }
            win_rect(8, 110, w - 16, 10, WC_WIN_BODY);
            snprintf(msg, sizeof msg, "keys: %s", keys);
            win_text(8, 110, WC_TEXT, msg);
        }
        win_present();
    }
    win_close();
    if (g_log) fclose(g_log);
    return 0;
}
