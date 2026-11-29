/* kernel/gui/userwin.c - DAY77d: 用户窗口。设计见 userwin.h。 */
#define LUMA_KERNEL_SIDE 1
#include "userwin.h"
#include "gui.h"
#include "../drivers/vga.h"
#include "../drivers/keyboard.h"
#include "../syscall/syscall.h"
#include "../core/errno.h"
#include "../proc/proc.h"
#include "../lib/string.h"
#include "../mm/pmm.h"
#include "../core/clock.h"

extern void elf_kill_ctrl_c(void);
extern void enable_interrupts(void);
extern void disable_interrupts(void);
extern const unsigned char *font_glyph(char c);

#define CANVAS_MAX_W 1280
#define CANVAS_MAX_H 720
#define CANVAS_MIN_W 64
#define CANVAS_MIN_H 48
#define QN 64

/* 画布放在页框池里（pmm_alloc），不放 .bss：.bss 只有 0x100000~0x2FFFFF 这 2 MB（后面就是 0x300000 的 GUI 后备缓冲，
 * 见 fsops.c 里 XFER_PHYS 的说明），装不下 900 KB。页框不连续，所以画布按“行”组织：
 * 一个页框放 4096/宽 行（宽 800 -> 5 行），g_rowp[y] 指向第 y 行。页框池恒等映射，内核可以直接读写。 */
#define CANVAS_FRAMES 256
static uint8_t *g_rowp[CANVAS_MAX_H];
static uint32_t g_frames[CANVAS_FRAMES];
static int g_nframes;
static int g_open, g_owner, g_cw, g_ch;

static int canvas_alloc(int w, int h)
{
    int rpf = 4096 / w;                                   /* 每页框放几行（w <= 1280 -> 至少 3） */
    int need = (h + rpf - 1) / rpf;
    g_nframes = 0;
    for (int i = 0; i < need; i++) {
        uint32_t pa = pmm_alloc();                        /* 已清零 */
        if (!pa) {
            while (g_nframes > 0) pmm_free(g_frames[--g_nframes]);
            return -1;
        }
        g_frames[g_nframes++] = pa;
    }
    for (int y = 0; y < h; y++)
        g_rowp[y] = (uint8_t *)(uintptr_t)(g_frames[y / rpf] + (uint32_t)(y % rpf) * (uint32_t)w);
    return 0;
}

static void canvas_free(void)
{
    while (g_nframes > 0) pmm_free(g_frames[--g_nframes]);
}
static luma_wevent_t g_q[QN];
static int g_qh, g_qn;
static int g_prev_btn;

static void push(int type, int a, int b, int c, int d)
{
    if (type == WE_MOUSE_MOVE && g_qn > 0) {                 /* 连续 MOVE 合并成最新的 */
        luma_wevent_t *last = &g_q[(g_qh + g_qn - 1) % QN];
        if (last->type == WE_MOUSE_MOVE) { last->a = a; last->b = b; last->c = c; last->d = 0; return; }
    }
    if (g_qn == QN) return;
    luma_wevent_t *e = &g_q[(g_qh + g_qn) % QN];
    e->type = type; e->a = a; e->b = b; e->c = c; e->d = d;
    g_qn++;
}

/* 连击计数（d 字段）：同一个键、500 ms 内、离上一次按下不超过 4 像素 = 连击数 +1，否则从 1 开始。
 * 内核数，程序只看 d：d == 2 就是双击，d == 3 三击。 */
/* 取值对齐主流桌面的默认：Windows DoubleClickTime 500 ms（macOS 默认也约 0.5 s；GNOME/KDE 400 ms，GTK/Qt 距离 5 px，Windows 4 px 矩形）。
 * 两次“按下”之间计时（和 Windows 一样不是松开到按下），所以按住不放不会变成双击。 */
#define CLICK_MS 500
#define CLICK_PX 4
static uint32_t g_last_ms; static int g_last_x, g_last_y, g_last_btn, g_clicks;

static int click_count(int x, int y, int pressed)
{
    uint32_t now = clock_ms();
    int dx = x - g_last_x, dy = y - g_last_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (g_clicks > 0 && pressed == g_last_btn && now - g_last_ms <= CLICK_MS && dx <= CLICK_PX && dy <= CLICK_PX)
        g_clicks++;
    else
        g_clicks = 1;
    g_last_ms = now; g_last_x = x; g_last_y = y; g_last_btn = pressed;
    return g_clicks;
}

static void on_mouse(int x, int y, int buttons)
{
    int pressed  = buttons & ~g_prev_btn;
    int released = g_prev_btn & ~buttons;
    g_prev_btn = buttons;
    if (pressed)       push(WE_MOUSE_DOWN, x, y, buttons, click_count(x, y, pressed));
    else if (released) push(WE_MOUSE_UP,   x, y, buttons, 0);
    else               push(WE_MOUSE_MOVE, x, y, buttons, 0);
}

static void on_wheel(int x, int y, int delta) { push(WE_WHEEL, x, y, delta, 0); }

static void draw_cb(int cx, int cy, int cw, int ch)
{
    int w = g_cw < cw ? g_cw : cw, h = g_ch < ch ? g_ch : ch;
    for (int y = 0; y < h; y++)
        vga_blit8(cx, cy + y, w, 1, g_rowp[y], g_cw);
}

static int mine(void) { return g_open && g_owner == proc_getpid(); }

int32_t userwin_open(uint32_t utitle, uint32_t usize)
{
    if (!g_gui_mode) return -LUMA_ENODEV;
    if (g_open || gui_modal_active()) return -LUMA_EBUSY;
    char title[48];
    uint32_t i = 0;
    for (; i < sizeof title; i++) {
        if (!luma_user_range_ok(utitle + i, 1)) return -LUMA_EFAULT;
        char c = *(const volatile char *)(uintptr_t)(utitle + i);
        if (c == 0) break;
        title[i] = c;
    }
    if (i == sizeof title) i = sizeof title - 1;
    title[i] = 0;
    if (!luma_user_range_ok(usize, 8)) return -LUMA_EFAULT;
    int32_t *sz = (int32_t *)(uintptr_t)usize;
    int w = sz[0], h = sz[1];
    if (w < CANVAS_MIN_W || h < CANVAS_MIN_H || w > CANVAS_MAX_W || h > CANVAS_MAX_H) return -LUMA_EINVAL;

    gui_modal_open(title, w + 4, h + TITLEBAR_H + 3, draw_cb);   /* 外框 = 客户区 + 边框/标题栏；超过桌面会被裁剪 */
    gui_modal_client_size(&g_cw, &g_ch);
    if (g_cw > CANVAS_MAX_W) g_cw = CANVAS_MAX_W;
    if (g_ch > CANVAS_MAX_H) g_ch = CANVAS_MAX_H;
    if (canvas_alloc(g_cw, g_ch) != 0) { gui_modal_close(); return -LUMA_ENOMEM; }
    for (int y = 0; y < g_ch; y++) memset(g_rowp[y], COL_WIN_BODY, (size_t)g_cw);
    g_qh = g_qn = 0; g_prev_btn = 0; g_clicks = 0;
    g_owner = proc_getpid();
    g_open = 1;
    gui_modal_set_hooks(on_mouse, on_wheel);
    sz[0] = g_cw; sz[1] = g_ch;
    return 0;
}

int32_t userwin_close(void)
{
    if (!mine()) return -LUMA_EBADF;
    gui_modal_close();
    canvas_free();
    g_open = 0;
    return 0;
}

void userwin_reset(void)
{
    if (mine()) { gui_modal_close(); canvas_free(); g_open = 0; }
}

static inline void put(int x, int y, int c)
{
    if ((unsigned)x < (unsigned)g_cw && (unsigned)y < (unsigned)g_ch) g_rowp[y][x] = (uint8_t)c;
}

static void fill(int x, int y, int w, int h, int c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_cw) w = g_cw - x;
    if (y + h > g_ch) h = g_ch - y;
    for (int r = 0; r < h; r++)
        for (int i = 0; i < w; i++) g_rowp[y + r][x + i] = (uint8_t)c;
}

static void line(int x0, int y0, int x1, int y1, int c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;     /* dy <= 0 */
    int err = dx + dy;
    for (int n = 0; n < 4000; n++) {
        put(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void text(int x, int y, const char *s, int c)
{
    int cx = x;
    for (; *s; s++) {
        if (*s == '\n') { cx = x; y += 10; continue; }
        const unsigned char *g = font_glyph(*s);
        if (g)
            for (int r = 0; r < 8; r++)
                for (int k = 0; k < 8; k++)
                    if (g[r] & (0x80 >> k)) put(cx + k, y + r, c);
        cx += 8;
    }
}

static void present(void)
{
    enable_interrupts();
    gui_modal_pump();
    disable_interrupts();
}

int32_t userwin_draw(uint32_t udraw)
{
    if (!mine()) return -LUMA_EBADF;
    if (!luma_user_range_ok(udraw, sizeof(luma_wdraw_t))) return -LUMA_EFAULT;
    luma_wdraw_t d;
    memcpy(&d, (const void *)(uintptr_t)udraw, sizeof d);
    d.text[sizeof d.text - 1] = 0;
    switch (d.op) {
    case WD_PRESENT: present(); break;
    case WD_CLEAR:   fill(0, 0, g_cw, g_ch, d.a); break;
    case WD_RECT:    fill(d.a, d.b, d.c, d.d, d.e); break;
    case WD_FRAME:
        if (d.c > 0 && d.d > 0) {
            fill(d.a, d.b, d.c, 1, d.e); fill(d.a, d.b + d.d - 1, d.c, 1, d.e);
            fill(d.a, d.b, 1, d.d, d.e); fill(d.a + d.c - 1, d.b, 1, d.d, d.e);
        }
        break;
    case WD_LINE:    line(d.a, d.b, d.c, d.d, d.e); break;
    case WD_PIXEL:   put(d.a, d.b, d.e); break;
    case WD_TEXT:    text(d.a, d.b, d.text, d.e); break;
    default: return -LUMA_EINVAL;
    }
    return 0;
}

int32_t userwin_event(uint32_t uev, uint32_t flags)
{
    if (!mine()) return -LUMA_EBADF;
    if (!luma_user_range_ok(uev, sizeof(luma_wevent_t))) return -LUMA_EFAULT;
    uint32_t t0 = clock_ms(), tmo = flags >> WIN_TMO_SHIFT;   /* 轮询：flags 的高位是超时毫秒数 */
    for (;;) {
        luma_wevent_t ev; int have = 0;
        if (g_qn > 0) {
            ev = g_q[g_qh]; g_qh = (g_qh + 1) % QN; g_qn--; have = 1;
        } else if (gui_modal_take_close()) {
            ev.type = WE_CLOSE; ev.a = ev.b = ev.c = ev.d = 0; have = 1;
        } else {
            unsigned char k = keyboard_read();
            if (k) { ev.type = WE_KEY; ev.a = k; ev.b = ev.c = ev.d = 0; have = 1; }
        }
        if (have) {
            memcpy((void *)(uintptr_t)uev, &ev, sizeof ev);
            return 1;
        }
        if (keyboard_take_ctrl_c())
            elf_kill_ctrl_c();                               /* 不返回 */
        if (flags & WIN_NOWAIT)
            return 0;
        if (tmo && clock_ms() - t0 >= tmo)
            return 0;                                        /* 超时：没有事件 */
        present();                                           /* 等待期间每次循环重绘一帧（内部限 ~60 fps） */
    }
}
