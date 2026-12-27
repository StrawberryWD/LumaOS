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
#include "../lib/font24.h"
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
#define UWN 6                                              /* 同时最多 6 个用户窗口（window1.c 里 UW_MAX 同值） */

/* 画布放在页框池里（pmm_alloc），不放 .bss：.bss 只有 0x100000~0x2FFFFF 这 2 MB（后面就是 0x300000 的 GUI 后备缓冲，
 * 见 fsops.c 里 XFER_PHYS 的说明），装不下 900 KB。页框不连续，所以画布按“行”组织：
 * 一个页框放 4096/宽 行（宽 800 -> 5 行），rowp[y] 指向第 y 行。页框池恒等映射，内核可以直接读写。 */
#define CANVAS_FRAMES 256
/* DAY78a: 每个用户程序一个窗口（槽）；槽按“拥有者 pid”找。gid = window1.c 里的窗口号（回调的第一个参数）。 */
typedef struct {
    int used, pid, gid, cw, ch;
    uint8_t *rowp[CANVAS_MAX_H];
    uint32_t frames[CANVAS_FRAMES];
    int nframes;
    luma_wevent_t q[QN];
    int qh, qn, prev_btn;
} uwin_t;
static uwin_t g_w[UWN];
static int g_kill_pid;                                    /* Ctrl+C 被别的进程读到时，记下该杀谁（焦点窗口的拥有者） */

static uwin_t *slot_of_gid(int gid)
{
    for (int i = 0; i < UWN; i++) if (g_w[i].used && g_w[i].gid == gid) return &g_w[i];
    return (uwin_t *)0;
}
static uwin_t *mine(void)
{
    int pid = proc_getpid();
    for (int i = 0; i < UWN; i++) if (g_w[i].used && g_w[i].pid == pid) return &g_w[i];
    return (uwin_t *)0;
}

static int canvas_alloc(uwin_t *u, int w, int h)
{
    int rpf = 4096 / w;                                   /* 每页框放几行（w <= 1280 -> 至少 3） */
    int need = (h + rpf - 1) / rpf;
    u->nframes = 0;
    for (int i = 0; i < need; i++) {
        uint32_t pa = pmm_alloc();                        /* 已清零 */
        if (!pa) {
            while (u->nframes > 0) pmm_free(u->frames[--u->nframes]);
            return -1;
        }
        u->frames[u->nframes++] = pa;
    }
    for (int y = 0; y < h; y++)
        u->rowp[y] = (uint8_t *)(uintptr_t)(u->frames[y / rpf] + (uint32_t)(y % rpf) * (uint32_t)w);
    return 0;
}

static void canvas_free(uwin_t *u)
{
    while (u->nframes > 0) pmm_free(u->frames[--u->nframes]);
}

static void push(uwin_t *u, int type, int a, int b, int c, int d)
{
    if (type == WE_MOUSE_MOVE && u->qn > 0) {                /* 连续 MOVE 合并成最新的 */
        luma_wevent_t *last = &u->q[(u->qh + u->qn - 1) % QN];
        if (last->type == WE_MOUSE_MOVE) { last->a = a; last->b = b; last->c = c; last->d = 0; return; }
    }
    if (u->qn == QN) return;
    luma_wevent_t *e = &u->q[(u->qh + u->qn) % QN];
    e->type = type; e->a = a; e->b = b; e->c = c; e->d = d;
    u->qn++;
}

/* 连击计数（d 字段）：同一个键、500 ms 内、离上一次按下不超过 4 像素 = 连击数 +1，否则从 1 开始。
 * 内核数，程序只看 d：d == 2 就是双击，d == 3 三击。只有一个鼠标，所以状态是全局的。 */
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

static void on_mouse(int gid, int x, int y, int buttons)
{
    uwin_t *u = slot_of_gid(gid);
    if (!u) return;
    int pressed  = buttons & ~u->prev_btn;
    int released = u->prev_btn & ~buttons;
    u->prev_btn = buttons;
    if (pressed)       push(u, WE_MOUSE_DOWN, x, y, buttons, click_count(x, y, pressed));
    else if (released) push(u, WE_MOUSE_UP,   x, y, buttons, 0);
    else               push(u, WE_MOUSE_MOVE, x, y, buttons, 0);
}

static void on_wheel(int gid, int x, int y, int delta)
{
    uwin_t *u = slot_of_gid(gid);
    if (u) push(u, WE_WHEEL, x, y, delta, 0);
}

static void draw_cb(int gid, int cx, int cy, int cw, int ch)
{
    uwin_t *u = slot_of_gid(gid);
    if (!u) return;
    int w = u->cw < cw ? u->cw : cw, h = u->ch < ch ? u->ch : ch;
    for (int y = 0; y < h; y++)
        vga_blit8(cx, cy + y, w, 1, u->rowp[y], u->cw);
}

int32_t userwin_open(uint32_t utitle, uint32_t usize)
{
    if (!g_gui_mode) return -LUMA_ENODEV;
    if (mine() || gui_modal_active()) return -LUMA_EBUSY;     /* 每个程序一个窗口；write 编辑器开着时也不行 */
    uwin_t *u = (uwin_t *)0;
    for (int i = 0; i < UWN; i++) if (!g_w[i].used) { u = &g_w[i]; break; }
    if (!u) return -LUMA_EBUSY;                               /* 窗口满了 */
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

    int gid = gui_uwin_open(title, w + 4, h + TITLEBAR_H + 3, draw_cb, on_mouse, on_wheel);   /* 外框 = 客户区 + 边框/标题栏；超过桌面会被裁剪 */
    if (gid < 0) return -LUMA_EBUSY;
    int cw, ch;
    gui_uwin_client_size(gid, &cw, &ch);
    if (cw > CANVAS_MAX_W) cw = CANVAS_MAX_W;
    if (ch > CANVAS_MAX_H) ch = CANVAS_MAX_H;
    if (canvas_alloc(u, cw, ch) != 0) { gui_uwin_close(gid); return -LUMA_ENOMEM; }
    for (int y = 0; y < ch; y++) memset(u->rowp[y], COL_WIN_BODY, (size_t)cw);
    u->qh = u->qn = 0; u->prev_btn = 0; g_clicks = 0;
    u->cw = cw; u->ch = ch; u->gid = gid; u->pid = proc_getpid();
    u->used = 1;
    sz[0] = cw; sz[1] = ch;
    return 0;
}

static void drop(uwin_t *u)
{
    gui_uwin_close(u->gid);
    canvas_free(u);
    u->used = 0;
}

int32_t userwin_close(void)
{
    uwin_t *u = mine();
    if (!u) return -LUMA_EBADF;
    drop(u);
    return 0;
}

void userwin_reset(void)
{
    uwin_t *u = mine();
    if (u) drop(u);
}

static uwin_t *g_cur;                                      /* 正在画的窗口（userwin_draw 开头设好） */
static inline void put(int x, int y, int c)
{
    if ((unsigned)x < (unsigned)g_cur->cw && (unsigned)y < (unsigned)g_cur->ch) g_cur->rowp[y][x] = (uint8_t)c;
}

static void fill(int x, int y, int w, int h, int c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_cur->cw) w = g_cur->cw - x;
    if (y + h > g_cur->ch) h = g_cur->ch - y;
    for (int r = 0; r < h; r++)
        for (int i = 0; i < w; i++) g_cur->rowp[y + r][x + i] = (uint8_t)c;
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

/* DAY95: the user canvas as a pixel sink for the 24-dot font (current window is set by userwin_event around the draw) */
static void put_cb(int x, int y, unsigned char c) { put(x, y, c); }
static void text14(int x, int y, const char *s, int c) { font14_draw_text_with(put_cb, x, y, s, (unsigned char)c); }   /* DAY102 */
static void text24(int x, int y, const char *s, int c) { font24_draw_text_with(put_cb, x, y, s, (unsigned char)c); }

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

/* 键盘：谁读到都行，按键送给“键盘焦点所在的窗口”（最上面没最小化的那个）的队列。Ctrl+C 杀焦点窗口的拥有者。 */
static void route_input(void)
{
    for (;;) {
        unsigned char k = keyboard_read();
        if (!k) break;
        uwin_t *f = slot_of_gid(gui_uwin_focus());
        if (f) push(f, WE_KEY, k, 0, 0, 0);
        else   gui_handle_key(k);              /* DAY85: 焦点在内置窗口（终端/设置）上：按键交给它，不能丢 */
    }
    if (gui_uwin_focus() >= 0 && keyboard_take_ctrl_c()) {
        uwin_t *f = slot_of_gid(gui_uwin_focus());
        g_kill_pid = f ? f->pid : proc_getpid();
    }
}

int32_t userwin_draw(uint32_t udraw)
{
    uwin_t *u = mine();
    if (!u) return -LUMA_EBADF;
    g_cur = u;
    if (!luma_user_range_ok(udraw, sizeof(luma_wdraw_t))) return -LUMA_EFAULT;
    luma_wdraw_t d;
    memcpy(&d, (const void *)(uintptr_t)udraw, sizeof d);
    d.text[sizeof d.text - 1] = 0;
    if (d.op != WD_PRESENT) gui_uwin_mark(u->gid);      /* DAY107 */
    switch (d.op) {
    case WD_PRESENT: present(); proc_yield(); break;     /* DAY78a: 也让别的进程跑一会儿 */
    case WD_CLEAR:   fill(0, 0, u->cw, u->ch, d.a); break;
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
    case WD_TEXT24:  text24(d.a, d.b, d.text, d.e); break;
    case WD_TEXT14:  text14(d.a, d.b, d.text, d.e); break;     /* DAY102 */
    default: return -LUMA_EINVAL;
    }
    return 0;
}

/* DAY91b: 窗口外框变了（最大化 / 还原 / 拖右下角）→ 客户区大小变了。画布是按打开时的大小建的，不跟着变，
 * 程序的内容就只画在左上角一块。这里按新客户区重建画布（清成底色），并发一个 WE_RESIZE（a=宽 b=高）让程序重排版重画。 */
static void check_resize(uwin_t *u)
{
    int cw, ch;
    gui_uwin_client_size(u->gid, &cw, &ch);
    if (cw > CANVAS_MAX_W) cw = CANVAS_MAX_W;
    if (ch > CANVAS_MAX_H) ch = CANVAS_MAX_H;
    if (cw < CANVAS_MIN_W) cw = CANVAS_MIN_W;
    if (ch < CANVAS_MIN_H) ch = CANVAS_MIN_H;
    if (cw == u->cw && ch == u->ch) return;
    int ow = u->cw, oh = u->ch;
    canvas_free(u);
    if (canvas_alloc(u, cw, ch) != 0) {                   /* 页框不够：退回旧大小（刚释放过，一定够） */
        cw = ow; ch = oh;
        if (canvas_alloc(u, cw, ch) != 0) { u->cw = u->ch = 0; return; }
    }
    for (int y = 0; y < ch; y++) memset(u->rowp[y], COL_WIN_BODY, (size_t)cw);
    u->cw = cw; u->ch = ch;
    if (cw != ow || ch != oh) push(u, WE_RESIZE, cw, ch, 0, 0);
}

int32_t userwin_event(uint32_t uev, uint32_t flags)
{
    uwin_t *u = mine();
    if (!u) return -LUMA_EBADF;
    if (!luma_user_range_ok(uev, sizeof(luma_wevent_t))) return -LUMA_EFAULT;
    uint32_t t0 = clock_ms(), tmo = flags >> WIN_TMO_SHIFT;   /* 轮询：flags 的高位是超时毫秒数 */
    for (;;) {
        luma_wevent_t ev; int have = 0;
        route_input();
        check_resize(u);
        if (g_kill_pid && g_kill_pid == u->pid) { g_kill_pid = 0; elf_kill_ctrl_c(); }   /* 不返回 */
        if (u->qn > 0) {
            ev = u->q[u->qh]; u->qh = (u->qh + 1) % QN; u->qn--; have = 1;
        } else if (gui_uwin_take_close(u->gid)) {
            ev.type = WE_CLOSE; ev.a = ev.b = ev.c = ev.d = 0; have = 1;
        }
        if (have) {
            memcpy((void *)(uintptr_t)uev, &ev, sizeof ev);
            return 1;
        }
        if (flags & WIN_NOWAIT)
            return 0;
        if (tmo && clock_ms() - t0 >= tmo)
            return 0;                                        /* 超时：没有事件 */
        present();                                           /* 等待期间每次循环重绘一帧（内部限 ~60 fps） */
        proc_yield();                                        /* DAY78a：让别的进程（别的窗口）也跑一会儿 */
        u = mine();
        if (!u) return -LUMA_EBADF;
    }
}
