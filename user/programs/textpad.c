/* user/programs/textpad.c - DAY77e: `textpad.sw 文件` —— GUI 文本编辑器（用户窗口）
 *
 * 在窗口里编辑一个文本文件（最大 60000 字节；文件不存在就当新文件，第一次保存时创建）。
 *   可打印字符插入；Enter 换行；Backspace / Delete 删除；方向键、Home/End、PgUp/PgDn 移动光标；
 *   鼠标点击定位光标，滚轮上下滚动；Ctrl+S 保存；Tab 插入 4 个空格；
 *   点 [x] 关闭：有没保存的修改时状态栏问 "y 保存并退出 / n 放弃 / Esc 取消"。
 * 数据结构：整个文件放在一块 malloc 的缓冲里，光标 = 一个字节偏移；“行/列”每次重绘时从头数出来（60 KB 以内很快）。
 * explorer.sw 双击文本文件时用 fork + execv 启动它。 */
#include "../include/luma.h"

#define MAXLEN  60000
#define ROW_H   10
#define TOP_Y   18
#define KEY_CTRL_S 0x13

static char *buf;
static int len, cur, top_row, left_col, modified, asking;
static const char *g_path;
static int g_w, g_h;
static char msg[64];

static int rows_visible(void) { int r = (g_h - TOP_Y - 16) / ROW_H; return r < 1 ? 1 : r; }
static int cols_visible(void) { int c = (g_w - 8) / 8; return c < 1 ? 1 : c; }

static int line_start(int off) { while (off > 0 && buf[off - 1] != '\n') off--; return off; }
static int line_end(int off)   { while (off < len && buf[off] != '\n') off++; return off; }
static int row_of(int off) { int r = 0; for (int i = 0; i < off; i++) if (buf[i] == '\n') r++; return r; }
static int total_rows(void) { return row_of(len) + 1; }
static int offset_of_row(int row)
{
    int off = 0;
    while (row > 0 && off < len) { off = line_end(off); if (off < len) off++; row--; }
    return off;
}

static void insert(const char *s, int n)
{
    if (len + n > MAXLEN) { snprintf(msg, sizeof msg, "file is full (%d bytes)", MAXLEN); return; }
    memmove(buf + cur + n, buf + cur, (size_t)(len - cur));
    memcpy(buf + cur, s, (size_t)n);
    len += n; cur += n; modified = 1; msg[0] = 0;
}

static void erase(int from, int n)
{
    memmove(buf + from, buf + from + n, (size_t)(len - from - n));
    len -= n; cur = from; modified = 1; msg[0] = 0;
}

static int save(void)
{
    FILE *f = fopen(g_path, "w");
    if (!f) { snprintf(msg, sizeof msg, "cannot save: %s", strerror(errno)); return -1; }
    size_t n = fwrite(buf, 1, (size_t)len, f);
    int rc = fclose(f);
    if (n != (size_t)len || rc != 0) { snprintf(msg, sizeof msg, "save failed: %s", strerror(errno)); return -1; }
    modified = 0;
    snprintf(msg, sizeof msg, "saved %d bytes", len);
    return 0;
}

static void scroll_to_cursor(void)
{
    int row = row_of(cur), col = cur - line_start(cur);
    if (row < top_row) top_row = row;
    if (row >= top_row + rows_visible()) top_row = row - rows_visible() + 1;
    if (col < left_col) left_col = col;
    if (col >= left_col + cols_visible() - 1) left_col = col - cols_visible() + 2;
    if (left_col < 0) left_col = 0;
}

static void draw(void)
{
    win_clear(WC_WIN_BODY);
    win_rect(0, 0, g_w, 14, WC_POPUP_BG);
    char head[100];
    snprintf(head, sizeof head, "%s%s", g_path, modified ? " *" : "");
    win_text(4, 3, WC_TEXT, head);
    win_frame(2, TOP_Y - 2, g_w - 4, g_h - TOP_Y - 12, WC_PANEL_BORDER);
    int off = offset_of_row(top_row), cols = cols_visible(), rows = rows_visible();
    int crow = row_of(cur), ccol = cur - line_start(cur);
    for (int r = 0; r < rows && off <= len; r++) {
        int e = line_end(off);
        char line[96];
        int n = 0;
        for (int i = off + left_col; i < e && n < cols && n < (int)sizeof line - 1; i++) line[n++] = buf[i];
        line[n] = 0;
        if (n) win_text(4, TOP_Y + r * ROW_H, WC_TEXT, line);
        if (top_row + r == crow) win_rect(4 + (ccol - left_col) * 8, TOP_Y + r * ROW_H - 1, 2, ROW_H, WC_TEXT);
        off = e + 1;
        if (e >= len) break;
    }
    win_rect(0, g_h - 14, g_w, 14, WC_POPUP_BG);
    char st[100];
    if (asking) snprintf(st, sizeof st, "Unsaved changes: y = save and quit, n = discard, Esc = cancel");
    else if (msg[0]) snprintf(st, sizeof st, "%s", msg);
    else snprintf(st, sizeof st, "Ln %d, Col %d   %d bytes   Ctrl+S = save", crow + 1, ccol + 1, len);
    win_text(4, g_h - 11, WC_TEXT, st);
    win_present();
}

static void move_vert(int delta)
{
    int col = cur - line_start(cur), row = row_of(cur) + delta;
    if (row < 0) row = 0;
    if (row >= total_rows()) row = total_rows() - 1;
    int s = offset_of_row(row), e = line_end(s);
    cur = (s + col <= e) ? s + col : e;
}

int main(int argc, char **argv)
{
    if (argc < 2) { dputs("usage: textpad.sw file\n", STDERR_FILENO); return 2; }
    g_path = argv[1];
    buf = malloc(MAXLEN + 1);
    if (!buf) { dputs("textpad: out of memory\n", STDERR_FILENO); return 1; }
    FILE *f = fopen(g_path, "r");
    if (f) {
        size_t n = fread(buf, 1, MAXLEN, f);
        int more = fgetc(f);
        fclose(f);
        len = (int)n;
        if (more != EOF) snprintf(msg, sizeof msg, "file truncated to %d bytes - do not save!", MAXLEN);
    } else if (errno != ENOENT) {
        dprintf(STDERR_FILENO, "textpad: %s: %s\n", g_path, strerror(errno));
        return 1;
    }
    int j = 0;                                              /* 去掉 '\r'，其它不可显示字符换成 '?'，'\t' 换成空格 */
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)buf[i];
        if (c == '\r') continue;
        buf[j++] = (c == '\t') ? ' ' : (c == '\n' || (c >= 32 && c < 127)) ? (char)c : '?';
    }
    len = j;
    g_w = 600; g_h = 320;
    if (win_open("Textpad", &g_w, &g_h) != 0) {
        dprintf(STDERR_FILENO, "textpad: cannot open a window: %s\n", strerror(errno));
        return 1;
    }
    draw();
    luma_wevent_t ev;
    for (;;) {
        if (win_event(&ev, 0) != 1) break;
        if (ev.type == WE_CLOSE) {
            if (!modified) break;
            asking = 1;
        } else if (ev.type == WE_RESIZE) {                  /* DAY91b：最大化/还原 */
            g_w = ev.a; g_h = ev.b;
        } else if (ev.type == WE_MOUSE_DOWN && !asking) {
            int row = top_row + (ev.b - TOP_Y) / ROW_H, col = left_col + (ev.a - 4) / 8;
            if (ev.b < TOP_Y) row = top_row;
            if (row < 0) row = 0;
            if (row >= total_rows()) row = total_rows() - 1;
            if (col < 0) col = 0;
            int s = offset_of_row(row), e = line_end(s);
            cur = (s + col <= e) ? s + col : e;
        } else if (ev.type == WE_WHEEL) {
            top_row -= ev.c * 3;
            if (top_row > total_rows() - 1) top_row = total_rows() - 1;
            if (top_row < 0) top_row = 0;
            draw();
            continue;
        } else if (ev.type == WE_KEY) {
            int k = ev.a;
            if (asking) {
                if (k == 'y' || k == 'Y') { if (save() == 0) break; asking = 0; }
                else if (k == 'n' || k == 'N') break;
                else if (k == KEY_ESC) asking = 0;
            } else if (k == KEY_CTRL_S) save();
            else if (k == '\n' || k == '\r') insert("\n", 1);
            else if (k == '\t') insert("    ", 4);
            else if (k == 8 || k == 127) { if (cur > 0) erase(cur - 1, 1); }
            else if (k == KEY_DEL) { if (cur < len) erase(cur, 1); }
            else if (k == KEY_LEFT) { if (cur > 0) cur--; }
            else if (k == KEY_RIGHT) { if (cur < len) cur++; }
            else if (k == KEY_UP) move_vert(-1);
            else if (k == KEY_DOWN) move_vert(1);
            else if (k == KEY_HOME) cur = line_start(cur);
            else if (k == KEY_END) cur = line_end(cur);
            else if (k == KEY_PGUP) move_vert(-rows_visible());
            else if (k == KEY_PGDN) move_vert(rows_visible());
            else if (k >= 32 && k < 127) { char c = (char)k; insert(&c, 1); }
        }
        scroll_to_cursor();
        draw();
    }
    win_close();
    free(buf);
    return 0;
}
