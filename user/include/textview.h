/* user/include/textview.h - DAY77f: 只读文字窗口（help.sw / version.sw / info.sw 共用）。
 * 文字来自内核 SYS_SYSINFO；窗口里可用滚轮 / 方向键 / PgUp / PgDn 滚动，Esc 或 [x] 关闭。
 * 文本模式（开不了窗口，-ENODEV）就把同样的文字打印到 stdout，所以终端里 `help` 也能用。 */
#ifndef LUMA_TEXTVIEW_H
#define LUMA_TEXTVIEW_H
#include "luma.h"

static int textview_run(const char *title, int what, int w, int h)
{
    static char text[4096];
    int n = sysinfo(what, text, sizeof text);
    if (n < 0) { dprintf(STDERR_FILENO, "%s: %s\n", title, strerror(errno)); return 1; }
    int size[2] = { w, h };
    if (win_open(title, &size[0], &size[1]) != 0) {
        if (errno == ENODEV) { dputs(text, STDOUT_FILENO); return 0; }
        dprintf(STDERR_FILENO, "%s: cannot open a window: %s\n", title, strerror(errno));
        return 1;
    }
    w = size[0]; h = size[1];
    int starts[200], lines = 0;
    starts[lines++] = 0;
    for (int i = 0; i < n && lines < 199; i++) if (text[i] == '\n') { text[i] = 0; if (i + 1 < n) starts[lines++] = i + 1; }
    int rows = (h - 8) / 10, top = 0;
    luma_wevent_t ev;
    for (;;) {
        int maxtop = lines > rows ? lines - rows : 0;
        if (top > maxtop) top = maxtop;
        if (top < 0) top = 0;
        win_clear(WC_WIN_BODY);
        for (int r = 0; r < rows && top + r < lines; r++) win_text(8, 6 + r * 10, WC_TEXT, text + starts[top + r]);
        if (maxtop > 0) {
            int th = (h - 8) * rows / lines; if (th < 8) th = 8;
            win_rect(w - 6, 4 + (h - 8 - th) * top / maxtop, 3, th, WC_SCROLLBAR);
        }
        win_present();
        if (win_event(&ev, 0) != 1) break;
        if (ev.type == WE_CLOSE) break;
        if (ev.type == WE_RESIZE) { w = ev.a; h = ev.b; rows = (h - 8) / 10; }
        else if (ev.type == WE_WHEEL) top -= ev.c * 3;
        else if (ev.type == WE_KEY) {
            if (ev.a == KEY_ESC || ev.a == 'q') break;
            else if (ev.a == KEY_UP) top--;
            else if (ev.a == KEY_DOWN) top++;
            else if (ev.a == KEY_PGUP) top -= rows;
            else if (ev.a == KEY_PGDN) top += rows;
            else if (ev.a == KEY_HOME) top = 0;
            else if (ev.a == KEY_END) top = lines;
        }
    }
    win_close();
    return 0;
}
#endif
