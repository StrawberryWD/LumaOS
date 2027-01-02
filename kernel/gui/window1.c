/* kernel/gui/window1.c - LumaOS 5.0 GUI Core
 *
 * DAY43 PRE-4 changes (this revision):
 *
 *   ① The `write` editor is a WINDOW: gui_modal_open()/gui_modal_pump()/
 *     modal_mouse(). Title-bar drag, [ ] maximize/restore, [_] minimize to a
 *     tab at the bottom-left (click it to restore; while minimized the
 *     desktop stays usable and write ignores typed keys), [x] = Esc. It is
 *     not part of windows[]/z_order[] because its owner is blocked inside a
 *     single shell_exec(); gui_modal_pump() polls the mouse itself.
 *
 *   ② 32bpp (VMware SVGA II): the GUI is unchanged - it still draws palette
 *     indices; vga_gfx.c converts at flip time. New: vga_blend_color() /
 *     vga_blend_rect() give REAL alpha on that indexed buffer through a
 *     pool of on-demand palette entries (see vga_gfx.c), identical on BGA
 *     8bpp and SVGA 32bpp.
 *
 *   ③ Opacity: with Settings > Window Opacity Sim ON the TITLE BAR of EVERY
 *     window (active or not, extra terminals, the write window) is blended
 *     with what is behind it (gui_title_fill, TITLE_ALPHA); the window
 *     CONTENT is always solid (PRE-3's checkerboard body is gone). The body
 *     is therefore drawn first and the title bar second, over the pixels
 *     that are still the desktop / the windows below (gui_draw_chrome).
 *
 *   ④ Top bar re-done macOS-style (logo, bold active-app menu, Programs,
 *     Help, [+ New Terminal] button, display mode, power menu; table-driven
 *     popups with hover highlight; hovering another title switches menus).
 *     Dock: 4 drawn icons (Terminal / Info / Settings / "+" New Terminal),
 *     focus backdrop, running marker, hover tooltip. Desktop: gradient
 *     wallpaper, same icons, labels with a 1px shadow drawn from the SAME
 *     origin as the text, soft window shadows (blend, not solid black).
 *     BUDGET RULE: every distinct (under, over, alpha) blend costs one of
 *     the 192 pool entries - keep alphas few (shadows 2, title 1, bands 8).
 *
 *   Also: Enter now runs a COPY of the input line and empties the live line
 *   first, so a long-running command (the write window) no longer shows the
 *   command twice.
 *
 * DAY43 PRE-3 changes (this revision):
 *
 *   ① DRAG (Settings could never be moved): in gui_handle_mouse() the
 *     "if (i == WIN_SETTINGS) {focus; settings_click; return;}" branch
 *     sat BEFORE the titlebar test and returned for EVERY click inside
 *     the Settings rectangle — titlebar included — so the drag state was
 *     never armed. The titlebar test now comes first; only clicks below
 *     the titlebar go to the Settings controls. Dragging a MAXIMIZED
 *     window now restores it first (like Windows), instead of leaving a
 *     full-screen-sized window stuck in "maximized" state at a new spot.
 *
 *   ② CAPACITY: MAX_WINDOWS 4 -> 8, dynamic window table. Ids 0..2 are the
 *     fixed apps, ids 3..7 are extra Terminal windows created by
 *     gui_window_new_terminal() / destroyed on close (see gui.h). z_order[]
 *     now holds exactly the LIVE windows (z_order_count changes at
 *     runtime); every hit-test already walked it, so they all keep working.
 *     Each extra terminal has a private terminal_t from g_extra_term[].
 *     g_terminal.redraw_needed stays the single global "something changed"
 *     flag for the whole desktop; it is cleared after every frame.
 *
 *   ② OPACITY: the Settings "Window Opacity Sim" switch (g_opacity_sim) was
 *     a no-op. gui_fill_body() now draws the BODY of every INACTIVE
 *     window as a 50% checkerboard when it is on, so the desktop / the
 *     windows behind show through. Titlebar, border, text and controls
 *     stay solid so the window remains readable. (8bpp indexed colour has
 *     no alpha channel; a checkerboard is the classic exact substitute.)
 *
 *   ③ terminal_render() now WRAPS long history lines to the window width
 *     instead of cutting them at visible_cols (an `echo` of 100+ chars used
 *     to lose its tail on screen even though the buffer held it).
 *
 * Original header continues below.
 *
 * STAGE3 changes (this revision):
 *
 *   INPUT HARDENING (①):
 *     gui_handle_key() dispatch is unchanged in shape but every branch
 *     now unconditionally marks g_terminal.redraw_needed = 1 after the
 *     window-specific handler runs, so a keypress can never be "eaten"
 *     silently if a handler forgets to set it. Terminal focus and click
 *     routing were audited end-to-end: IRQ1 -> keyboard_read() ->
 *     gui_handle_key() -> terminal_handle_key() -> redraw_needed=1 ->
 *     gui_refresh() draw. Clicking the Terminal window (titlebar or
 *     body) always calls gui_window_focus(WIN_TERMINAL) which sets
 *     active_window and raises z-order in one place.
 *
 *   Z-ORDER (②):
 *     z_order[] unchanged in concept: index 0 = back-most, last = front.
 *     gui_window_raise(id) moves a window to front. ALL hit-testing
 *     (buttons, resize handle, titlebar drag, body click) walks
 *     z_order[] top-to-bottom (reverse) so the topmost visible window
 *     always wins. The previously-unused spare slot (window 3) is kept
 *     out of z_order entirely to avoid stray hit-tests.
 *
 *   MAXIMIZE / MINIMIZE (③):
 *     Maximize now always uses DESK_X/DESK_Y/DESK_W/DESK_H (not
 *     hand-rolled DOCK_W/MENUBAR_H math) so it can never disagree with
 *     the desktop clip area. Restoring uses the saved geometry. Content
 *     renderers (terminal_render / settings draw / info draw) always
 *     read windows[id].x/y/w/h fresh on every draw call — never cached
 *     or hardcoded — so maximize/restore/resize all stay visually
 *     correct immediately.
 *
 *   RESIZE (④, NEW):
 *     Each visible, non-maximized window gets an 8x8 resize grip in its
 *     bottom-right corner (COL_RESIZE_HANDLE). Mouse-down on the grip
 *     enters resize mode (resize_win/resize_off_x/resize_off_y, mirrors
 *     the existing drag_win pattern). While resizing, w/h are updated
 *     live, clamped to MIN_WIN_W x MIN_WIN_H and to the desktop bounds
 *     (cannot resize under the menu bar or dock, or off the right/
 *     bottom edge of the screen). Mouse-up ends the resize.
 *
 *   LIGHT THEME (⑤):
 *     gui_set_palette() now builds the palette from g_theme_light
 *     (default 1 = light). All draw code still only ever references
 *     colour *indices* (COL_*), so switching themes is just a palette
 *     reprogram + full redraw — no drawing code changes.
 *
 *   SCROLL WHEEL (NEW, requested):
 *     gui_refresh() polls mouse_consume_wheel() every frame and calls
 *     gui_handle_wheel(mx,my,delta) when non-zero. gui_handle_wheel()
 *     routes to whichever window is under the cursor: Terminal scrolls
 *     its history buffer, Info/Settings scroll their content lists.
 *
 *   FIXES carried from Stage 1/2:
 *     DRV-1: terminal_newline scroll keeps total_lines = TERM_BUF_ROWS.
 *     DRV-2: terminal visible columns computed from window width.
 *     popup hit-test areas corrected for 800x450 menubar layout.
 */

#include "../core/kernel.h"
#include "../core/bootinfo.h"
#include "gui.h"
#include "dirty.h"      /* DAY107 */
#include "../proc/proc.h"
#include "../mm/aspace.h"
#include "../drivers/keyboard.h"
#include "../fs/vfs/vfs.h"      /* DAY43: vfs_root / vfs_mount_name_of() for the prompt */
#include "../shell/shell.h"    /* DAY43: shell_get_cwd() */
#include "../lib/string.h"
#include "../lib/font24.h"   /* DAY97: scaled 24-dot text in the chrome */
#include "../lib/i18n.h"
#include "../drivers/drivers.h"   /* mouse_poll_drain */

/* ---- external drivers ---- */
#include "../core/clock.h"

/* DAY72+: 光标闪烁和帧率都按真实毫秒计（见 kernel/core/clock.h）。
 * 光标：每 530 ms 翻转一次（Windows/多数终端的默认节奏）。gui_blink_on() 返回当前相位是否“亮”。
 * 帧率：GUI_FRAME_MS = 16 ms（约 60 帧/秒）。鼠标/键盘每次循环都照常轮询（输入不延迟），但整屏重绘 +
 * 提交给显卡最多每 16 ms 一次：鼠标快速滑动时多个位移合并成一帧，不再每个循环都重绘一遍整个桌面。 */
#define GUI_BLINK_MS 530
#define GUI_FRAME_MS 16
/* DAY108: a frame is drawn in several passes, so time and pointer are latched for its duration */
static int g_in_frame, g_fblink, g_fmx, g_fmy;
int gui_blink_on(void) { return g_in_frame ? g_fblink : ((clock_ms() / GUI_BLINK_MS) & 1u) == 0; }

extern int mouse_x, mouse_y, mouse_left_button, mouse_right_button;
extern int mouse_consume_wheel(void);

/* ---- forward decls from window2.c ---- */
void gui2_tick(void);
void gui2_draw_overlay(void);
void gui_window2_init(void);
void gui_window2_key(unsigned char key);
void gui_window2_scroll(int delta);
void gui_window2_settings_init(void);
void gui_window2_settings_key(unsigned char key);
void gui_window2_settings_draw(void);
void gui_window2_settings_scroll(int delta);
int  gui_window2_settings_click(int x, int y); /* returns 1 if handled */
void gui_window2_info_draw(void);              /* draws Info content, z-order-safe */

/* ===== Globals ===== */
gui_window_t windows[MAX_WINDOWS];
terminal_t   g_terminal;
int          active_window = WIN_TERMINAL;

/* DAY43: g_gui_mode / modal overlay hook.
 *
 * g_gui_mode is 0 in the text-mode build and until gui_init() has run,
 * 1 afterwards. Shell commands that talk to the screen DIRECTLY (today:
 * `write`, whose editor needs per-keystroke redraws while still inside
 * ONE shell_exec() call) read it to choose between "draw with console_*
 * (VGA text memory 0xB8000)" and "draw with the GUI overlay below".
 * In BGA graphics mode the text memory is not displayed at all, which
 * is exactly why `write` used to look frozen in the GUI: it drew into
 * invisible memory and then blocked in keyboard_getchar() while the
 * only code that repaints the framebuffer (gui_refresh) could not run.
 *
 * g_modal_draw is the hook such a command installs; gui_draw_frame()
 * calls it after all windows are drawn, so the command's panel sits on
 * top of the desktop. gui_modal_pump() is the "one iteration of the
 * GUI loop" the command calls while it waits for a key. */
int          g_gui_mode    = 0;
dock_item_t  dock_items[DOCK_APPS];
desk_icon_t  desk_icons[DESK_ICON_MAX];
int          desk_icon_count = 0;

/* Stage 3: theme + settings-owned toggles (definitions; declared extern
 * in gui.h so window2.c and this file share one copy). */
int g_theme_light        = 1;   /* default: light theme */
int g_show_desktop_icons = 0;       /* DAY77f: off by default (the dock is the one launcher) */
int g_dock_pos = DOCK_LEFT;          /* DAY77f: Settings -> Dock */
int g_opacity_sim        = 0;

/* ===== Z-ORDER array =====
 * z_order[0] = drawn first (back), z_order[MAX_WINDOWS-1] = drawn last (front).
 * Only WIN_TERMINAL/WIN_INFO/WIN_SETTINGS ever participate; the spare
 * window slot (id 3) is never placed in z_order and never drawn.
 */
static int z_order[MAX_WINDOWS];
static int z_order_count = 3; /* PRE-3: number of LIVE windows (3..MAX_WINDOWS), front of z_order[] */

/* PRE-3: private terminals for the dynamic windows (ids GUI_EXTRA_FIRST..),
 * 113 236 bytes each.
 *
 * They are NOT ordinary .bss arrays, and that is deliberate: the kernel
 * is linked at 0x10000 and its .bss already ends at ~0x79000, only ~0x27000
 * bytes below 0xA0000 — the start of VGA/ROM space in the PC memory map.
 * A first version with `static terminal_t g_extra_term[5]` put the 2nd
 * terminal across 0xA0000 (writes into video RAM, input silently lost —
 * found in QEMU: the 3rd window never accepted keys). The pool therefore
 * sits in plain RAM at 0x00500000 (map: 0x10000 kernel, 0x100000 .bss (stack 16 KB first; must end before 0x300000), 0x200000 loader stack
 * top, 0x300000 back buffer, 0x400000 SVGA prev_frame, 0x500000 THIS,
 * 5 x 113 236 B = 553 KB; free up to the -m 256 limit). terminal_init()
 * fully initialises a slot when its window is created. */
#define GUI_TERM_POOL  0x00500000u
#define g_extra_term   ((terminal_t *)GUI_TERM_POOL)
static int        win_alive[MAX_WINDOWS];      /* 1 = slot holds a live window */
/* id of the window terminal_render() is drawing (for gui_fill_body) */
static int        g_render_win = WIN_TERMINAL;

/* DAY85: 统一叠放戳。内置窗口（windows[]/z_order[]）和用户窗口（uw[]/uw_z[]）各自保持自己的顺序，但每次“提到最前”都盖一个全局递增的戳，
 * 画图、点击命中、键盘焦点都按戳比较——所以终端可以盖在 Explorer 上，反过来也行（以前用户窗口永远在内置窗口之上）。 */
static unsigned g_zstamp;
static unsigned win_zs[MAX_WINDOWS];
static unsigned uw_zs[6];                       /* UW_MAX（6）；下面 uw[] 定义处有静态断言式检查 */

/* Raise window `id` to front (top of the live z_order range) */
static void gui_window_raise(int id)
{
    if (id >= 0 && id < MAX_WINDOWS) win_zs[id] = ++g_zstamp;
    int pos = -1;
    for (int i = 0; i < z_order_count; i++) {
        if (z_order[i] == id) { pos = i; break; }
    }
    if (pos < 0 || pos == z_order_count - 1) return; /* not found or already front */
    for (int i = pos; i < z_order_count - 1; i++)
        z_order[i] = z_order[i + 1];
    z_order[z_order_count - 1] = id;
}

static int prev_mx = 0, prev_my = 0, prev_ml = 0, prev_mr = 0;
static int click_prev_left = 0;       /* DAY78a: gui_handle_mouse 里判断“刚按下”用的上一次左键状态 */


/* ---- drag state ---- */
static int drag_win   = -1;
static int drag_off_x = 0;
static int drag_off_y = 0;

/* ---- resize state (④ NEW) ---- */
static int resize_win   = -1;
static int resize_off_x = 0;   /* cursor offset from window's bottom-right corner at grab time */
static int resize_off_y = 0;

/* ---- per-window maximize state ---- */
static int win_maximized[MAX_WINDOWS];
static int win_saved_x[MAX_WINDOWS], win_saved_y[MAX_WINDOWS];
static int win_saved_w[MAX_WINDOWS], win_saved_h[MAX_WINDOWS];

/* ===== Palette ===== */
static void gui_set_palette_dark(void)
{
    /* Standard 16 (VGA-ish) */
    vga_set_palette( 0,  0,  0,  0);
    vga_set_palette( 1,  0,  0, 42);
    vga_set_palette( 2,  0, 42,  0);
    vga_set_palette( 3,  0, 42, 42);
    vga_set_palette( 4, 42,  0,  0);
    vga_set_palette( 5, 42,  0, 42);
    vga_set_palette( 6, 42, 21,  0);
    vga_set_palette( 7, 42, 42, 42);
    vga_set_palette( 8, 21, 21, 21);
    vga_set_palette( 9, 21, 21, 63);
    vga_set_palette(10, 21, 63, 21);
    vga_set_palette(11, 21, 63, 63);
    vga_set_palette(12, 63, 21, 21);
    vga_set_palette(13, 63, 21, 63);
    vga_set_palette(14, 63, 63, 21);
    vga_set_palette(15, 63, 63, 63);

    /* DAY57 Material (Google dark) palette. 6-bit DAC values = 8-bit / 4.
     *   surface  #292A2D  container #35363A  bg #202124
     *   primary  #8AB4F8  primary-container #174EA6
     *   on-surface #E8EAED  on-surface-variant #9AA0A6  outline #5F6368 */
    vga_set_palette(COL_DESKTOP,    7, 14, 26);   /* deep blue wallpaper         */
    vga_set_palette(COL_MENUBAR,   10, 10, 11);   /* top app bar  #292A2D        */
    vga_set_palette(COL_MENUTEXT,  58, 58, 59);
    vga_set_palette(COL_DOCK_BG,    9,  9, 10);   /* navigation rail             */
    vga_set_palette(COL_DOCK_ICON0, 0, 30, 55);
    vga_set_palette(COL_DOCK_ICON1,10, 40, 20);
    vga_set_palette(COL_WIN_TITLE, 13, 13, 14);   /* top bar of the active window */
    vga_set_palette(COL_WIN_BODY,  10, 10, 11);   /* surface                      */
    vga_set_palette(COL_WIN_BORDER,24, 26, 26);   /* outline                      */
    vga_set_palette(COL_WIN_INACT,  9,  9, 10);
    vga_set_palette(COL_TERM_BG,    7,  8,  8);
    vga_set_palette(COL_TERM_FG,   50, 52, 50);
    vga_set_palette(COL_TERM_CUR,  34, 45, 62);
    vga_set_palette(COL_BTN_CLOSE, 60, 34, 32);   /* #F28B82 */
    vga_set_palette(COL_BTN_MIN,   63, 53, 24);   /* #FDD663 */
    vga_set_palette(COL_BTN_MAX,   32, 50, 37);   /* #81C995 */
    vga_set_palette(COL_SHADOW,     0,  0,  1);
    vga_set_palette(COL_POPUP_BG,  13, 13, 14);   /* surface container            */
    vga_set_palette(COL_SCROLLBAR, 14, 14, 15);
    vga_set_palette(COL_SCROLLTHM, 34, 45, 62);
    vga_set_palette(COL_WIN_TITLE_INACTIVE, 9, 9, 10);
    vga_set_palette(COL_RESIZE_HANDLE,      38, 40, 41);
    vga_set_palette(COL_DESKTOP_ICON_BG,    13, 13, 14);
    vga_set_palette(COL_SETTINGS_BG,        10, 10, 11);
    vga_set_palette(COL_TEXT_PRIMARY,       58, 58, 59);
    vga_set_palette(COL_TEXT_SECONDARY,     38, 40, 41);
    vga_set_palette(COL_BTN_TOGGLE_ON,      34, 45, 62);   /* primary    */
    vga_set_palette(COL_BTN_TOGGLE_OFF,     24, 26, 26);   /* outline    */
    vga_set_palette(COL_PANEL_BORDER,       16, 17, 18);
}

/* ⑤ Light theme: bright desktop / menu / dock / titlebars, near-white
 * content backgrounds, dark text. Button semantic colours (red/yellow/
 * green) kept but toned to sit well on a light background. */
static void gui_set_palette_light(void)
{
    /* Standard 16 — keep VGA-standard so terminal ANSI-ish colour codes
     * (LRED/LGREEN/LCYAN/etc used by the shell) still read clearly on
     * a light terminal background. */
    vga_set_palette( 0,  0,  0,  0);
    vga_set_palette( 1,  0,  0, 42);
    vga_set_palette( 2,  0, 40,  0);
    vga_set_palette( 3,  0, 42, 42);
    vga_set_palette( 4, 45,  0,  0);
    vga_set_palette( 5, 42,  0, 42);
    vga_set_palette( 6, 42, 21,  0);
    vga_set_palette( 7, 42, 42, 42);
    vga_set_palette( 8, 21, 21, 21);
    vga_set_palette( 9, 10, 20, 50);
    vga_set_palette(10,  5, 45,  5);
    vga_set_palette(11, 10, 45, 45);
    vga_set_palette(12, 50, 10, 10);
    vga_set_palette(13, 45, 10, 45);
    vga_set_palette(14, 50, 42,  0);
    vga_set_palette(15, 63, 63, 63);

    /* DAY57 Material (Google light) palette.
     *   surface #FFFFFF  surface-variant #F1F3F4  outline #DADCE0
     *   primary #1A73E8  primary-container #D2E3FC
     *   on-surface #202124  on-surface-variant #5F6368 */
    vga_set_palette(COL_DESKTOP,   46, 58, 63);   /* soft sky wallpaper          */
    vga_set_palette(COL_MENUBAR,   62, 62, 63);   /* top app bar                 */
    vga_set_palette(COL_MENUTEXT,   8,  8,  9);
    vga_set_palette(COL_DOCK_BG,   61, 61, 62);   /* navigation rail             */
    vga_set_palette(COL_DOCK_ICON0,30, 45, 60);
    vga_set_palette(COL_DOCK_ICON1,35, 50, 35);
    vga_set_palette(COL_WIN_TITLE, 52, 56, 63);   /* primary container #D2E3FC   */
    vga_set_palette(COL_WIN_BODY,  63, 63, 63);   /* surface                     */
    vga_set_palette(COL_WIN_BORDER,54, 55, 56);   /* outline                     */
    vga_set_palette(COL_WIN_INACT, 60, 60, 61);   /* surface variant             */
    vga_set_palette(COL_TERM_BG,   60, 60, 61);
    vga_set_palette(COL_TERM_FG,    8,  9, 10);
    vga_set_palette(COL_TERM_CUR,   6, 29, 58);
    vga_set_palette(COL_BTN_CLOSE, 54, 12,  9);   /* #D93025 */
    vga_set_palette(COL_BTN_MIN,   62, 42,  0);   /* #F9AB00 */
    vga_set_palette(COL_BTN_MAX,    7, 36, 15);   /* #1E8E3E */
    vga_set_palette(COL_SHADOW,    40, 41, 43);
    vga_set_palette(COL_POPUP_BG,  63, 63, 63);
    vga_set_palette(COL_SCROLLBAR, 59, 59, 60);
    vga_set_palette(COL_SCROLLTHM, 36, 38, 40);
    vga_set_palette(COL_WIN_TITLE_INACTIVE, 60, 60, 61);
    vga_set_palette(COL_RESIZE_HANDLE,      36, 38, 40);
    vga_set_palette(COL_DESKTOP_ICON_BG,    60, 60, 61);
    vga_set_palette(COL_SETTINGS_BG,        63, 63, 63);
    vga_set_palette(COL_TEXT_PRIMARY,        8,  8,  9);
    vga_set_palette(COL_TEXT_SECONDARY,     24, 26, 26);
    vga_set_palette(COL_BTN_TOGGLE_ON,       6, 29, 58);   /* primary    */
    vga_set_palette(COL_BTN_TOGGLE_OFF,     38, 40, 41);   /* outline    */
    vga_set_palette(COL_PANEL_BORDER,       58, 58, 59);
}

/* PRE-4: icon / menu / label colours (indices 45..56) for both themes */
static void gui_set_palette_extra(int light)
{
    /* DAY57: Google Material accents. Tiles are flat (no gloss/outline). */
    vga_set_palette(COL_ICON_TERM,  light ? 12 : 16, light ? 14 : 18, light ? 16 : 20);  /* #32 36 3C / grey  */
    vga_set_palette(COL_ICON_INFO,   6, 29, 58);    /* #1A73E8 Google blue  */
    vga_set_palette(COL_ICON_SET,   24, 26, 26);    /* #5F6368 grey         */
    vga_set_palette(COL_ICON_NEW,    7, 36, 15);    /* #1E8E3E Google green */
    vga_set_palette(COL_MENU_HILITE, 6, 29, 58);    /* primary              */
    vga_set_palette(COL_MENU_HILITE_TEXT, 63, 63, 63);
    vga_set_palette(COL_LABEL_TEXT,  63, 63, 63);
    vga_set_palette(COL_LABEL_SHADOW, 2,  4, 10);
    vga_set_palette(COL_ICON_GLYPH,  63, 63, 63);
    vga_set_palette(COL_DOCK_HILITE, light ? 52 : 5, light ? 56 : 20, light ? 63 : 41);  /* primary container */
    vga_set_palette(COL_ICON_EDGE,    4,  6, 10);
    vga_set_palette(COL_MENUBAR_LINE, light ? 54 : 16, light ? 55 : 17, light ? 56 : 18);
}

void gui_set_palette(void)
{
    if (g_theme_light) gui_set_palette_light();
    else                gui_set_palette_dark();
    gui_set_palette_extra(g_theme_light);
}

void gui_apply_theme(int light)
{
    g_theme_light = light ? 1 : 0;
    vga_blend_reset();          /* DAY58b: drop the old theme's blend entries (a full redraw follows) */
    gui_set_palette();
    g_terminal.redraw_needed = 1;
}

/* ===== DAY58b: run-time resolution ===== */
int g_screen_w = 800, g_screen_h = 450;

/* Window geometry helper: keep a window inside the desktop area. */
static void gui_fit_rect(int *x, int *y, int *w, int *h)
{
    if (*w > DESK_W) *w = DESK_W;
    if (*h > DESK_H) *h = DESK_H;
    if (*x + *w > DESK_X + DESK_W) *x = DESK_X + DESK_W - *w;
    if (*y + *h > DESK_Y + DESK_H) *y = DESK_Y + DESK_H - *h;
    if (*x < DESK_X) *x = DESK_X;
    if (*y < DESK_Y) *y = DESK_Y;
}

/* Re-fit every window after the desktop rectangle changed (resolution or dock position).
 * old_dw/old_dh = the OLD desktop size: a window that covered it keeps covering the new one. */
static void uw_refit(void);
static void gui_refit_windows(int old_dw, int old_dh)
{
    for (int i = 0; i < MAX_WINDOWS; i++) {
        gui_window_t *wd = &windows[i];
        if (wd->w <= 0 || wd->h <= 0) continue;
        if (win_maximized[i] || (wd->w >= old_dw - 16 && wd->h >= old_dh - 16)) {
            /* "covers the desktop" stays covering the desktop */
            if (win_maximized[i]) {
                wd->x = DESK_X; wd->y = DESK_Y; wd->w = DESK_W; wd->h = DESK_H;
            } else {
                wd->x = DESK_X + 4; wd->y = DESK_Y + 4;
                wd->w = DESK_W - 8; wd->h = DESK_H - 8;
            }
        } else {
            gui_fit_rect(&wd->x, &wd->y, &wd->w, &wd->h);
        }
        if (win_saved_w[i] > 0) gui_fit_rect(&win_saved_x[i], &win_saved_y[i], &win_saved_w[i], &win_saved_h[i]);
    }
    uw_refit();
    g_terminal.redraw_needed = 1;
}

extern int mouse_x, mouse_y;
int gui_set_resolution(int w, int h)
{
    int ow = g_screen_w, oh = g_screen_h;
    if (w == ow && h == oh) return 0;
    if (vga_set_resolution(w, h) != 0) return -1;
    g_screen_w = w; g_screen_h = h;

    int dock_side = (g_dock_pos == DOCK_LEFT || g_dock_pos == DOCK_RIGHT) ? DOCK_W : 0;
    int dock_bot  = (g_dock_pos == DOCK_BOTTOM) ? DOCK_H : 0;
    gui_refit_windows(ow - dock_side, oh - MENUBAR_H - dock_bot);
    gui_dock_layout();
    if (mouse_x >= SCREEN_W) mouse_x = SCREEN_W - 1;
    if (mouse_y >= SCREEN_H) mouse_y = SCREEN_H - 1;
    g_terminal.redraw_needed = 1;
    return 0;
}

/* DAY77f: move the dock (0 left, 1 bottom, 2 right, 3 hidden). The desktop rectangle changes, so every window is
 * re-fitted: a maximized window follows the new rectangle, the others are only nudged back inside it. */
void gui_set_dock_pos(int pos)
{
    if (pos < DOCK_LEFT || pos > DOCK_HIDDEN || pos == g_dock_pos) return;
    int old_dw = DESK_W, old_dh = DESK_H;
    g_dock_pos = pos;
    gui_dock_layout();
    gui_refit_windows(old_dw, old_dh);
}

/* ===== gui_clip ===== */
int gui_clip(int *x, int *y, int *w, int *h,
             int cx, int cy, int cw, int ch)
{
    int x1 = *x, y1 = *y, x2 = *x + *w, y2 = *y + *h;
    int cx2 = cx + cw, cy2 = cy + ch;
    if (x1 < cx) x1 = cx;
    if (y1 < cy) y1 = cy;
    if (x2 > cx2) x2 = cx2;
    if (y2 > cy2) y2 = cy2;
    *x = x1; *y = y1; *w = x2 - x1; *h = y2 - y1;
    return (*w > 0 && *h > 0);
}

/* =====================================================================
 * DAY43 PRE-4: shared drawing helpers (icons, popups, translucency)
 * ===================================================================== */

#define TITLE_ALPHA   185   /* title bar: 72% title colour over what is behind (Opacity ON) */

/* Title-bar fill. With the Settings "Window Opacity Sim" switch ON the
 * colour is BLENDED with whatever is already in the back buffer (the
 * desktop or a lower window), so the bar is truly see-through; the window
 * CONTENT is never translucent. (PRE-3 did the opposite: it stippled the
 * body of inactive windows.) */

/* ---- DAY57 Material: rounded shapes ---------------------------------
 * rr_inset(r,k): how many pixels row k (0 = outermost row) of a corner of
 * radius r is cut away. Pixel-centre test on doubled coordinates, so the
 * arc is symmetric and needs no division or square root. */
static int rr_inset(int r, int k)
{
    if (k >= r) return 0;
    int b = 2 * r - 2 * k - 1;
    for (int dx = 0; dx < r; dx++) {
        int a = 2 * r - 2 * dx - 1;
        if (a * a + b * b <= 4 * r * r) return dx;
    }
    return r;
}

/* Rounded rectangle. alpha 0 = solid, 1..254 = blended over what is in the
 * back buffer. `top` / `bot` choose which pair of corners is rounded. */
void gui_round_rect_ex(int x, int y, int w, int h, int r, unsigned char c,
                       int alpha, int top, int bot)
{
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 0) r = 0;
    int rt = top ? r : 0, rb = bot ? r : 0;
    int mid0 = rt, mid1 = h - rb;                /* rows [mid0, mid1) are full width */
    for (int i = 0; i < rt; i++) {
        int in = rr_inset(r, i);
        if (alpha) vga_blend_rect(x + in, y + i, w - 2 * in, 1, c, alpha);
        else       vga_draw_rect (x + in, y + i, w - 2 * in, 1, c);
    }
    if (mid1 > mid0) {
        if (alpha) vga_blend_rect(x, y + mid0, w, mid1 - mid0, c, alpha);
        else       vga_draw_rect (x, y + mid0, w, mid1 - mid0, c);
    }
    for (int i = 0; i < rb; i++) {
        int in = rr_inset(r, i);
        int yy = y + h - 1 - i;
        if (alpha) vga_blend_rect(x + in, yy, w - 2 * in, 1, c, alpha);
        else       vga_draw_rect (x + in, yy, w - 2 * in, 1, c);
    }
}

void gui_round_rect(int x, int y, int w, int h, int r, unsigned char c)
{
    gui_round_rect_ex(x, y, w, h, r, c, 0, 1, 1);
}

/* Material elevation: ONE soft rounded shadow, offset down/right. It is
 * clipped OUT of the surface rectangle itself: a translucent title bar must
 * see the wallpaper (or the window below) through it, not a darkened copy.
 * The alpha is fixed: every distinct (under colour, alpha) pair costs one
 * entry of the 192-entry blend pool. */
#define SHADOW_A0 56
static void gui_draw_shadow_r(int x, int y, int w, int h, int r)
{
    int sx = x - 1, sy = y + 1, sw = w + 4, sh = h + 4, sr = r + 3;
    if (sr > sw / 2) sr = sw / 2;
    if (sr > sh / 2) sr = sh / 2;
    for (int i = 0; i < sh; i++) {
        int k = (i < sr) ? i : (sh - 1 - i < sr ? sh - 1 - i : sr);
        int in = rr_inset(sr, k);
        int x0 = sx + in, x1 = sx + sw - in;               /* [x0, x1) */
        int yy = sy + i;
        if (yy >= y && yy < y + h) {                       /* beside the surface */
            if (x0 < x)     vga_blend_rect(x0, yy, (x1 < x ? x1 : x) - x0, 1, COL_BLACK, SHADOW_A0);
            if (x1 > x + w) vga_blend_rect(x0 > x + w ? x0 : x + w, yy, x1 - (x0 > x + w ? x0 : x + w), 1, COL_BLACK, SHADOW_A0);
        } else {
            vga_blend_rect(x0, yy, x1 - x0, 1, COL_BLACK, SHADOW_A0);
        }
    }
}

/* DAY97: UI text. English UI + pure ASCII = the 8x8 font exactly as before; Chinese UI (`ui zh`) or any non-ASCII text = the 24-dot
 * font scaled to GUI_TXT_H px (CJK fallback zh-CN <-> zh-TW inside font24). Labels are English keys, translated by ui_tr() at draw time
 * (window titles stay English internally: they are also lookup keys). */
int g_hidpi;
#define GUI_TXT_H (g_hidpi ? 24 : 14)
static int gui_txt_zh(const char *s) { if (ui_is_zh() || g_hidpi) return 1; for (; *s; s++) if ((unsigned char)*s >= 0x80) return 1; return 0; }
static int gui_text_w(const char *en)
{
    const char *t = ui_tr(en);
    if (font14_ready()) return font14_text_width(t);                  /* DAY99: crisp hinted 14 px font, always */
    return gui_txt_zh(t) ? font24_text_width_scaled(t, GUI_TXT_H) : (int)strlen(t) * 8;
}
/* DAY98c: text must never leave its frame. While g_clip_w > 0, gui_text() shortens a too-wide string to the longest prefix (cut on a
 * character boundary, UTF-8 aware) that fits together with a trailing "..", measured with the real font metrics. */
static int g_clip_w;
static void gui_text_raw(int x, int y, const char *en, unsigned char col);
static void gui_text(int x, int y, const char *en, unsigned char col)
{
    if (g_clip_w > 0) {
        int maxw = g_clip_w;
        const char *t = ui_tr(en);
        if (gui_text_w(t) <= maxw) { gui_text_raw(x, y, t, col); return; }
        char buf[112]; size_t n = strlen(t); if (n > 100) n = 100;
        int best = -1; const char *p = t;
        while (*p && (size_t)(p - t) < n) {
            const char *q = p; font_utf8_next(&q);
            size_t e = (size_t)(q - t); if (e > n) break;
            memcpy(buf, t, e); buf[e] = '.'; buf[e + 1] = '.'; buf[e + 2] = 0;
            if (gui_text_w(buf) > maxw) break;
            best = (int)e; p = q;
        }
        if (best < 0) return;
        memcpy(buf, t, (size_t)best); buf[best] = '.'; buf[best + 1] = '.'; buf[best + 2] = 0;
        gui_text_raw(x, y, buf, col);
        return;
    }
    gui_text_raw(x, y, en, col);
}
static void gui_text_raw(int x, int y, const char *en, unsigned char col)
{
    const char *t = ui_tr(en);
    if (font14_ready()) { vga_draw_text14(x, y - 4, t, col); return; }     /* y = 8x8-style top; the 16-row cell is centred on it */
    if (gui_txt_zh(t)) vga_draw_text_scaled(x, y - (GUI_TXT_H - 8) / 2 + 1, t, col, GUI_TXT_H);
    else               vga_draw_string(x, y, (char *)t, col);
}

/* DAY102: non-static entry points for window2.c (Settings draws its labels through the same translated, clipped text path) */
void gui_ui_text(int x, int y, const char *en, unsigned char col) { gui_text(x, y, en, col); }
int  gui_ui_text_w(const char *en) { return gui_text_w(en); }

/* text with a 1px drop shadow (labels on the desktop) */
static void gui_draw_text_shadow(int x, int y, char *s, unsigned char fg, unsigned char sh)
{
    gui_text(x + 1, y + 1, s, sh);
    gui_text(x,     y,     s, fg);
}

/* faux-bold: same string twice, 1px apart */
static void gui_draw_text_bold(int x, int y, char *s, unsigned char col)
{
    gui_text(x,     y, s, col);
    gui_text(x + 1, y, s, col);
}

/* DAY57: flat Material tile, corner radius s/3 (squircle-ish), no gloss */
static void gui_draw_tile(int x, int y, int s, unsigned char color)
{
    gui_round_rect(x, y, s, s, s / 3, color);
}

void gui_fill_disc(int cx, int cy, int r, unsigned char c)
{
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r / 2)
                vga_put_pixel(cx + dx, cy + dy, c);
}

#define ICON_TERM    0
#define ICON_INFO    1
#define ICON_SET     2
#define ICON_NEWTERM 3
#define ICON_FILES   4          /* DAY77f: folder  (explorer.sw) */
#define ICON_TEXT    5          /* DAY77f: page with lines (textpad.sw) */

/* One app icon: tile + glyph, centred in an s x s square at (x,y). The
 * glyph is drawn from primitives around the tile centre, so the same code
 * serves the 36px dock icons and the 40px desktop icons. */
static void gui_draw_app_icon(int kind, int x, int y, int s)
{
    unsigned char bg = (kind == ICON_TERM) ? COL_ICON_TERM
                     : (kind == ICON_INFO) ? COL_ICON_INFO
                     : (kind == ICON_SET)  ? COL_ICON_SET
                     : (kind == ICON_FILES) ? COL_ICON_INFO : (kind == ICON_TEXT) ? COL_ICON_NEW : COL_ICON_NEW;
    gui_draw_tile(x, y, s, bg);
    int cx = x + s / 2, cy = y + s / 2;
    unsigned char g = COL_ICON_GLYPH;

    if (kind == ICON_TERM) {
        for (int i = 0; i <= 6; i++) {                       /* ">" chevron */
            vga_draw_rect(cx - 9 + i, cy - 7 + i, 2, 2, COL_LGREEN);
            vga_draw_rect(cx - 9 + i, cy + 5 - i, 2, 2, COL_LGREEN);
        }
        vga_draw_rect(cx + 1, cy + 4, 8, 2, g);              /* "_" cursor  */
    } else if (kind == ICON_INFO) {
        vga_draw_circle(cx, cy, 10, g);
        vga_draw_circle(cx, cy, 9,  g);
        vga_draw_rect(cx - 1, cy - 6, 3, 3, g);              /* dot of the i */
        vga_draw_rect(cx - 1, cy - 1, 3, 8, g);              /* stem         */
    } else if (kind == ICON_SET) {
        static const signed char tp[8][2] = {{0,-10},{0,10},{-10,0},{10,0},{-7,-7},{7,-7},{-7,7},{7,7}};
        for (int i = 0; i < 8; i++)
            vga_draw_rect(cx + tp[i][0] - 1, cy + tp[i][1] - 1, 3, 3, g);   /* teeth */
        gui_fill_disc(cx, cy, 7, g);                                        /* body  */
        gui_fill_disc(cx, cy, 3, bg);                                       /* hole  */
    } else if (kind == ICON_FILES) {                         /* folder: tab + body */
        vga_draw_rect(cx - 11, cy - 7, 9, 3, g);
        vga_draw_rect(cx - 11, cy - 4, 22, 14, g);
        vga_draw_rect(cx - 9, cy - 1, 18, 9, bg);
    } else if (kind == ICON_TEXT) {                          /* page with text lines */
        vga_draw_rect(cx - 8, cy - 10, 16, 20, g);
        vga_draw_rect(cx - 6, cy - 8, 12, 16, bg);
        for (int i = 0; i < 4; i++) vga_draw_rect(cx - 4, cy - 5 + i * 4, 8, 2, g);
    } else {                                                 /* new terminal: frame + plus */
        vga_draw_hline(cx - 11, cy - 9, 22, g);
        vga_draw_hline(cx - 11, cy + 9, 22, g);
        vga_draw_vline(cx - 11, cy - 9, 19, g);
        vga_draw_vline(cx + 10, cy - 9, 19, g);
        vga_draw_rect(cx - 1, cy - 6, 3, 13, g);             /* + vertical   */
        vga_draw_rect(cx - 6, cy - 1, 13, 3, g);             /* + horizontal */
    }
}

/* ===== popup menus (macOS-style, table driven) ===== */
enum {
    A_NONE = 0, A_ABOUT, A_SETTINGS, A_SHUTDOWN, A_REBOOT, A_NEWTERM,
    A_CLOSEWIN, A_MINWIN, A_ZOOMWIN, A_HELP, A_VERSION, A_SETUP
};
typedef struct { const char *label; int act; } mitem_t;      /* label "-" = separator */

#define MENU_LOGO  1
#define MENU_APP   2
#define MENU_HELP  3          /* DAY77f: the Programs menu and the power menu are gone (dock + logo menu cover them) */
#define MENU_ITEM_H (g_hidpi ? 24 : 18)
#define MENU_SEP_H  (g_hidpi ? 9 : 7)

static const mitem_t menu_logo[]  = { {"About LumaOS", A_ABOUT}, {"System Settings", A_SETTINGS},
                                      {"-", 0}, {"Shut Down", A_SHUTDOWN}, {"Restart", A_REBOOT} };
/* DAY86: only when booted from the install medium (Live mode): launch the Setup wizard (setup.sw, doc/installer-spec.md) */
static const mitem_t menu_logo_live[] = { {"About LumaOS", A_ABOUT}, {"System Settings", A_SETTINGS},
                                      {"Install LumaOS...", A_SETUP},
                                      {"-", 0}, {"Shut Down", A_SHUTDOWN}, {"Restart", A_REBOOT} };
static const mitem_t menu_app[]   = { {"New Terminal", A_NEWTERM}, {"-", 0}, {"Minimize", A_MINWIN},
                                      {"Zoom", A_ZOOMWIN}, {"Close Window", A_CLOSEWIN} };
static const mitem_t menu_help[]  = { {"Help", A_HELP}, {"Version", A_VERSION} };

static const mitem_t *menu_items(int m, int *n)
{
    switch (m) {
    case MENU_LOGO:  if (boot_is_cd()) { *n = 6; return menu_logo_live; } *n = 5; return menu_logo;
    case MENU_APP:   *n = 5; return menu_app;
    default:         *n = 2; return menu_help;
    }
}

/* popup state (declared here: the menu helpers below need it) */
static int popup_menu = 0;          /* 0 = none, MENU_* otherwise */

/* DAY98b: HiDPI on/off: the bars change height, so the desktop rectangle changes -> every window is re-fitted (user windows get WE_RESIZE) */
int gui_set_hidpi(int on)
{
    on = on ? 1 : 0;
    if (on == g_hidpi) return 0;
    int old_dw = DESK_W, old_dh = DESK_H;
    g_hidpi = on;
    gui_dock_layout();
    gui_refit_windows(old_dw, old_dh);
    popup_menu = 0;
    return 0;
}

/* ---- menu-bar geometry (recomputed from the active window's title) ---- */
#define MB_LOGO_W   (26 + gui_text_w("LumaOS") + 4)     /* 78 with the 8x8 font */
static char app_name[24];

static void menubar_app_name(void)
{
    const char *t = (active_window >= 0 && (windows[active_window].flags & WIN_VISIBLE))
                  ? windows[active_window].title : "Desktop";
    int i = 0;
    while (t[i] && i < 14) { app_name[i] = t[i]; i++; }
    if (t[i]) {                                          /* cut on a UTF-8 boundary */ int k = i; while (k > 0 && ((unsigned char)t[k] & 0xC0) == 0x80) k--; i = k; }
    app_name[i] = 0;
}

/* x/width of the title of menu m (MENU_LOGO..MENU_HELP) */
static void menubar_title_rect(int m, int *x, int *w)
{
    int ax = MB_LOGO_W + 6;
    int aw = gui_text_w(app_name) + 14;
    int hx = ax + aw;
    int hw = gui_text_w("Help") + 14;
    switch (m) {
    case MENU_LOGO: *x = 0;  *w = MB_LOGO_W; break;
    case MENU_APP:  *x = ax; *w = aw; break;
    default:        *x = hx; *w = hw; break;
    }
}

static int menubar_menu_at(int x)
{
    for (int m = MENU_LOGO; m <= MENU_HELP; m++) {
        int mx, mw; menubar_title_rect(m, &mx, &mw);
        if (x >= mx && x < mx + mw) return m;
    }
    return 0;
}


/* popup rectangle of menu m */
static void popup_rect(int m, int *px, int *py, int *pw, int *ph)
{
    int n; const mitem_t *it = menu_items(m, &n);
    int maxl = 0, h = 4;
    for (int i = 0; i < n; i++) {
        int l = gui_text_w(it[i].label);
        if (it[i].label[0] != '-' && l > maxl) maxl = l;
        h += (it[i].label[0] == '-' && !it[i].label[1]) ? MENU_SEP_H : MENU_ITEM_H;
    }
    *pw = maxl + 26;
    *ph = h;
    *py = MENUBAR_H;
    { int tw; menubar_title_rect(m, px, &tw); if (*px < 4) *px = 4; }
}

/* which item index is at (x,y) inside popup m, -1 if none/separator */
static int popup_item_at(int m, int x, int y)
{
    int px, py, pw, ph; popup_rect(m, &px, &py, &pw, &ph);
    if (x < px || x >= px + pw || y < py || y >= py + ph) return -1;
    int n; const mitem_t *it = menu_items(m, &n);
    int ry = py + 2;
    for (int i = 0; i < n; i++) {
        int sep = (it[i].label[0] == '-' && !it[i].label[1]);
        int h = sep ? MENU_SEP_H : MENU_ITEM_H;
        if (y >= ry && y < ry + h) return sep ? -1 : i;
        ry += h;
    }
    return -1;
}

static void popup_draw(int m)
{
    int px, py, pw, ph; popup_rect(m, &px, &py, &pw, &ph);
    gui_draw_shadow_r(px, py, pw, ph, 6);
    gui_round_rect(px, py, pw, ph, 6, COL_PANEL_BORDER);              /* outline */
    gui_round_rect(px + 1, py + 1, pw - 2, ph - 2, 5, COL_POPUP_BG);  /* surface */
    int hov = popup_item_at(m, g_fmx, g_fmy);
    int n; const mitem_t *it = menu_items(m, &n);
    int ry = py + 2;
    for (int i = 0; i < n; i++) {
        int sep = (it[i].label[0] == '-' && !it[i].label[1]);
        if (sep) {
            vga_draw_hline(px + 8, ry + MENU_SEP_H / 2, pw - 16, COL_PANEL_BORDER);
            ry += MENU_SEP_H;
            continue;
        }
        unsigned char tc = COL_MENUTEXT;
        if (i == hov) {
            gui_round_rect(px + 4, ry, pw - 8, MENU_ITEM_H, 6, COL_MENU_HILITE);   /* pill */
            tc = COL_MENU_HILITE_TEXT;
        }
        gui_text(px + 12, GUI_TEXT_Y(ry, MENU_ITEM_H), it[i].label, tc);
        ry += MENU_ITEM_H;
    }
}

/* ===== MenuBar (macOS-style) =====
 *   [logo] LumaOS | <App name, bold> | Help        ...   mode
 * The bar is translucent (blended over the wallpaper). The title of the open
 * menu is highlighted; the bold item is the active window's title. */
void gui_draw_menubar(void)
{
    menubar_app_name();

    vga_blend_rect(0, 0, SCREEN_W, MENUBAR_H, COL_MENUBAR, 215);
    vga_draw_hline(0, MENUBAR_H - 1, SCREEN_W, COL_MENUBAR_LINE);

    /* open-menu highlight behind its title */
    if (popup_menu >= MENU_LOGO && popup_menu <= MENU_HELP) {
        int hx, hw; menubar_title_rect(popup_menu, &hx, &hw);
        gui_round_rect(hx + 1, 2, hw - 2, MENUBAR_H - 4, 7, COL_MENU_HILITE);   /* pill */
    }
    unsigned char t_logo = (popup_menu == MENU_LOGO) ? COL_MENU_HILITE_TEXT : COL_MENUTEXT;
    unsigned char t_app  = (popup_menu == MENU_APP)  ? COL_MENU_HILITE_TEXT : COL_MENUTEXT;
    unsigned char t_help = (popup_menu == MENU_HELP) ? COL_MENU_HILITE_TEXT : COL_MENUTEXT;

    /* logo: small rounded tile with an "L" */
    int mdy = (MENUBAR_H - 20) / 2;
    gui_draw_tile(8, 4 + mdy, 12, COL_ICON_INFO);
    vga_draw_rect(12, 7 + mdy, 2, 6, COL_ICON_GLYPH);
    vga_draw_rect(12, 11 + mdy, 5, 2, COL_ICON_GLYPH);
    gui_draw_text_bold(26, GUI_TEXT_Y(0, MENUBAR_H), "LumaOS", t_logo);

    int x, w;
    menubar_title_rect(MENU_APP, &x, &w);
    gui_draw_text_bold(x + 7, GUI_TEXT_Y(0, MENUBAR_H), app_name, t_app);
    menubar_title_rect(MENU_HELP, &x, &w);
    gui_text(x + 7, GUI_TEXT_Y(0, MENUBAR_H), "Help", t_help);

    /* right side: only the display mode (DAY77f: the "+ New Terminal" button and the power icon were duplicates
     * of the App menu / logo menu entries and were removed) */
    char *mode = vga_gfx_is_svga() ? "SVGA 32bpp" : "BGA 8bpp";
    gui_text(SCREEN_W - 10 - gui_text_w(mode), GUI_TEXT_Y(0, MENUBAR_H), mode, COL_TEXT_SECONDARY);

    if (popup_menu) popup_draw(popup_menu);
}

/* ===== Dock (DAY77f: left / bottom / right / hidden, Settings -> Dock) =====
 * One launcher for everything: Terminal, Files, Text, Info, Settings. Icons are laid out by gui_dock_layout()
 * for the current g_dock_pos; hit-testing, drawing, the tooltip and the "running" marker all follow it. */
#define DOCK_ICON_STEP (DOCK_ICON_SZ + 10)

static void dock_rect(int *x, int *y, int *w, int *h)
{
    switch (g_dock_pos) {
    case DOCK_BOTTOM: *x = 0; *y = SCREEN_H - DOCK_H; *w = SCREEN_W; *h = DOCK_H; break;
    case DOCK_RIGHT:  *x = SCREEN_W - DOCK_W; *y = MENUBAR_H; *w = DOCK_W; *h = SCREEN_H - MENUBAR_H; break;
    case DOCK_HIDDEN: *x = *y = *w = *h = 0; break;
    default:          *x = 0; *y = MENUBAR_H; *w = DOCK_W; *h = SCREEN_H - MENUBAR_H; break;
    }
}

static int dock_contains(int x, int y)
{
    int dx, dy, dw, dh; dock_rect(&dx, &dy, &dw, &dh);
    return dw > 0 && x >= dx && x < dx + dw && y >= dy && y < dy + dh;
}

void gui_dock_layout(void)
{
    int dx, dy, dw, dh; dock_rect(&dx, &dy, &dw, &dh);
    int total = DOCK_APPS * DOCK_ICON_STEP - 10;
    for (int i = 0; i < DOCK_APPS; i++) {
        if (g_dock_pos == DOCK_BOTTOM) {
            dock_items[i].x = (SCREEN_W - total) / 2 + i * DOCK_ICON_STEP;
            dock_items[i].y = dy + (DOCK_H - DOCK_ICON_SZ) / 2;
        } else {
            dock_items[i].x = dx + (DOCK_W - DOCK_ICON_SZ) / 2;
            dock_items[i].y = MENUBAR_H + 10 + i * DOCK_ICON_STEP;
        }
    }
}

static int dock_hover_item(int x, int y)
{
    if (!dock_contains(x, y)) return -1;
    for (int i = 0; i < DOCK_APPS; i++)
        if (x >= dock_items[i].x - 3 && x < dock_items[i].x + DOCK_ICON_SZ + 3 &&
            y >= dock_items[i].y - 3 && y < dock_items[i].y + DOCK_ICON_SZ + 3) return i;
    return -1;
}

/* DAY85b: Explorer / Textpad / About 是用户窗口，但在 Dock 里有自己的图标：Dock 图标显示它们的状态（运行标记 / 最小化变暗 / 焦点底色），
 * 最小化就收进 Dock（不再变成桌面底部的小标签）；没有 Dock 图标的用户窗口（help / version / 示例程序）仍用底部小标签。 */
static const char *dock_uw_title(int win_id);                               /* DOCK_ACT_* -> 窗口标题前缀，其它 NULL */
static int  uw_dock_state(const char *title, int *minimized, int *focused); /* 1 = 有这个窗口 */
static int  uw_has_dock_icon(const char *title);

void gui_draw_dock(void)
{
    if (g_dock_pos == DOCK_HIDDEN) return;
    int dx, dy, dw, dh; dock_rect(&dx, &dy, &dw, &dh);
    vga_draw_rect(dx, dy, dw, dh, COL_DOCK_BG);
    if (g_dock_pos == DOCK_LEFT)        vga_draw_vline(dx + dw - 1, dy, dh, COL_PANEL_BORDER);
    else if (g_dock_pos == DOCK_RIGHT)  vga_draw_vline(dx, dy, dh, COL_PANEL_BORDER);
    else                                vga_draw_hline(dx, dy, dw, COL_PANEL_BORDER);

    int hov = dock_hover_item(g_fmx, g_fmy);

    for (int i = 0; i < DOCK_APPS; i++) {
        dock_item_t *d = &dock_items[i];
        int wid = d->win_id;
        int open      = (wid >= 0 && (windows[wid].flags & WIN_VISIBLE));
        int minimized = (wid >= 0 && (windows[wid].flags & WIN_MINIMIZED));
        int focused   = (wid >= 0 && wid == active_window && open && !minimized);
        {   const char *ut = dock_uw_title(wid);                          /* DAY85b: 用户窗口的状态 */
            if (ut) { int um = 0, uf = 0; open = uw_dock_state(ut, &um, &uf); minimized = open && um; focused = open && uf; }
        }

        if (focused)
            gui_round_rect(d->x - 4, d->y - 4, DOCK_ICON_SZ + 8, DOCK_ICON_SZ + 8, 14, COL_DOCK_HILITE);   /* active pill */

        gui_draw_app_icon(d->app_id, d->x, d->y, DOCK_ICON_SZ);
        if (i == hov)
            gui_round_rect_ex(d->x, d->y, DOCK_ICON_SZ, DOCK_ICON_SZ, DOCK_ICON_SZ / 3, COL_WHITE, 60, 1, 1);
        if (minimized)
            gui_round_rect_ex(d->x, d->y, DOCK_ICON_SZ, DOCK_ICON_SZ, DOCK_ICON_SZ / 3, COL_DOCK_BG, 120, 1, 1);

        /* "running" marker on the screen-edge side of the dock */
        if (open) {
            if (g_dock_pos == DOCK_BOTTOM)     vga_draw_rect(d->x + DOCK_ICON_SZ / 2 - 5, SCREEN_H - 3, 10, 3, COL_MENU_HILITE);
            else if (g_dock_pos == DOCK_RIGHT) vga_draw_rect(SCREEN_W - 3, d->y + DOCK_ICON_SZ / 2 - 5, 3, 10, COL_MENU_HILITE);
            else                               vga_draw_rect(0, d->y + DOCK_ICON_SZ / 2 - 5, 3, 10, COL_MENU_HILITE);
        }
    }

}

/* DAY85b: Dock 的悬停提示单独画，在所有窗口（内置 + 用户）之后——否则会被盖在窗口下面 */
#define TIP_H (g_hidpi ? 24 : 20)
static void gui_draw_dock_tooltip(void)
{
    static int shown, sx, sy, sw;                    /* DAY107: it can appear on a frame where nothing else changed */
    if (g_dock_pos == DOCK_HIDDEN) { shown = 0; return; }
    int dx, dy, dw, dh; dock_rect(&dx, &dy, &dw, &dh);
    int hov = dock_hover_item(g_fmx, g_fmy);
    if (hov >= 0) {
        dock_item_t *d = &dock_items[hov];
        int tw = gui_text_w(d->label) + (g_hidpi ? 16 : 12);
        int tx, ty;
        if (g_dock_pos == DOCK_BOTTOM)      { tx = d->x + DOCK_ICON_SZ / 2 - tw / 2; ty = dy - TIP_H - 4; }
        else if (g_dock_pos == DOCK_RIGHT)  { tx = dx - tw - 4; ty = d->y + DOCK_ICON_SZ / 2 - TIP_H / 2; }
        else                                { tx = dx + dw + 4; ty = d->y + DOCK_ICON_SZ / 2 - TIP_H / 2; }
        if (tx < 2) tx = 2;
        if (tx + tw > SCREEN_W - 2) tx = SCREEN_W - 2 - tw;
        if (!shown || tx != sx || ty != sy || tw != sw) {
            if (shown) dirty_add(sx - 8, sy - 8, sw + 16, TIP_H + 16);
            dirty_add(tx - 8, ty - 8, tw + 16, TIP_H + 16);
            shown = 1; sx = tx; sy = ty; sw = tw;
        }
        gui_draw_shadow_r(tx, ty, tw, TIP_H, 5);
        gui_round_rect(tx, ty, tw, TIP_H, 5, COL_PANEL_BORDER);
        gui_round_rect(tx + 1, ty + 1, tw - 2, TIP_H - 2, 4, COL_POPUP_BG);
        gui_text(tx + (g_hidpi ? 8 : 6), GUI_TEXT_Y(ty, TIP_H), d->label, COL_MENUTEXT);
    } else if (shown) {
        dirty_add(sx - 8, sy - 8, sw + 16, TIP_H + 16);
        shown = 0;
    }
}

/* ===== Desktop ===== */
void gui_draw_desktop(void)
{
    /* wallpaper: DAY58c - a single flat colour (COL_DESKTOP). The vertical
     * gradient was removed on request: with a 6-bit DAC it showed as bands. */
    vga_draw_rect(0, 0, SCREEN_W, SCREEN_H, COL_DESKTOP);

    if (g_show_desktop_icons) {
        for (int i = 0; i < desk_icon_count; i++) {
            if (desk_icons[i].visible)
                gui_draw_desktop_icon(&desk_icons[i]);
        }
    }
}

/* desk_icon_t.color carries the ICON_* kind; label is centred under the
 * tile with a 1px shadow that is offset from the SAME origin as the text
 * (the old label strip was a separate rectangle that did not line up). */
void gui_draw_desktop_icon(const desk_icon_t *icon)
{
    if (!icon) return;
    gui_draw_shadow_r(icon->x, icon->y, DESK_ICON_SZ, DESK_ICON_SZ, DESK_ICON_SZ / 3);
    gui_draw_app_icon((int)icon->color, icon->x, icon->y, DESK_ICON_SZ);

    int tw = gui_text_w(icon->label);
    int tx = icon->x + (DESK_ICON_SZ - tw) / 2;
    int ty = icon->y + DESK_ICON_SZ + 5;
    if (tw > DESK_ICON_SZ + 24) { tw = DESK_ICON_SZ + 24; tx = icon->x + (DESK_ICON_SZ - tw) / 2; }     /* DAY98c: stay inside the icon cell */
    g_clip_w = tw; gui_draw_text_shadow(tx, ty, (char *)icon->label, COL_LABEL_TEXT, COL_LABEL_SHADOW); g_clip_w = 0;

    if (icon->win_id >= 0 && icon->win_id == active_window &&
        (windows[icon->win_id].flags & WIN_VISIBLE) &&
        !(windows[icon->win_id].flags & WIN_MINIMIZED)) {
        vga_draw_rect(icon->x + DESK_ICON_SZ / 2 - 2, ty + 11, 4, 2, COL_LABEL_TEXT);
    }
}

/* ===== Cursor ===== */
void gui_draw_cursor(int x, int y)
{
    static const unsigned char cur[8][8] = {
        {2,0,0,0,0,0,0,0},
        {2,2,0,0,0,0,0,0},
        {2,1,2,0,0,0,0,0},
        {2,1,1,2,0,0,0,0},
        {2,1,1,1,2,0,0,0},
        {2,1,2,2,0,0,0,0},
        {2,2,0,2,2,0,0,0},
        {0,0,0,0,2,0,0,0},
    };
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            if      (cur[r][c] == 2) vga_put_pixel(x+c, y+r, COL_BLACK);
            else if (cur[r][c] == 1) vga_put_pixel(x+c, y+r, COL_WHITE);
}

/* ===== Window init ===== */
void gui_window_init(int id, int x, int y, int w, int h,
                     const char *title, unsigned char flags)
{
    if (id < 0 || id >= MAX_WINDOWS) return;
    gui_window_t *win = &windows[id];
    win->x = x; win->y = y; win->w = w; win->h = h;
    win->flags = (unsigned char)(flags | WIN_VISIBLE);
    win->drag_ox = win->drag_oy = 0;
    win->saved_x = x; win->saved_y = y;
    win->saved_w = w; win->saved_h = h;
    int ti = 0;
    while (title[ti] && ti < 31) { win->title[ti] = title[ti]; ti++; }
    win->title[ti] = 0;
    win_maximized[id] = 0;
}

/* ===== Window focus =====
 * Single source of truth for "who owns keyboard focus + is on top".
 * Every click path (button row, titlebar, body, dock) funnels through
 * this function so active_window and z_order can never drift apart. */
void gui_window_focus(int id)
{
    if (id < 0 || id >= MAX_WINDOWS) return;
    if (!(windows[id].flags & WIN_VISIBLE)) return;
    if (  windows[id].flags & WIN_MINIMIZED) return;
    active_window = id;
    for (int i = 0; i < MAX_WINDOWS; i++) {
        if (i == id) windows[i].flags |=  WIN_ACTIVE;
        else         windows[i].flags &= (unsigned char)~WIN_ACTIVE;
    }
    gui_window_raise(id);
    g_terminal.redraw_needed = 1;
}

/* ===== DAY43 PRE-3: dynamic window table helpers ===== */
terminal_t *gui_terminal_of(int id)
{
    if (id == WIN_TERMINAL) return &g_terminal;
    if (id >= GUI_EXTRA_FIRST && id < MAX_WINDOWS && win_alive[id] &&
        (windows[id].flags & WIN_HAS_TERM))
        return &g_extra_term[id - GUI_EXTRA_FIRST];
    return (terminal_t *)0;
}

int gui_window_count(void)
{
    int n = 0;
    for (int i = 0; i < z_order_count; i++) {
        int id = z_order[i];
        if (id >= 0 && id < MAX_WINDOWS && (windows[id].flags & WIN_VISIBLE)) n++;
    }
    return n;
}

/* Focus the front-most visible, non-minimized window (z_order top->bottom).
 * If there is none, active_window becomes -1 (nobody has the keyboard). */
static unsigned gui_uwin_top_stamp(void);       /* 最上面没最小化的用户窗口的戳；没有 0 */
void gui_focus_topmost(void)
{
    for (int zi = z_order_count - 1; zi >= 0; zi--) {
        int id = z_order[zi];
        if (id < 0 || id >= MAX_WINDOWS) continue;
        if (!(windows[id].flags & WIN_VISIBLE)) continue;
        if (  windows[id].flags & WIN_MINIMIZED) continue;
        if (gui_uwin_top_stamp() > win_zs[id]) break;      /* DAY85: 最前面的是用户窗口：键盘归它，内置窗口不当焦点 */
        gui_window_focus(id);
        return;
    }
    active_window = -1;
    for (int i = 0; i < MAX_WINDOWS; i++) windows[i].flags &= (unsigned char)~WIN_ACTIVE;
    g_terminal.redraw_needed = 1;
}

/* Remove an extra (dynamic) window completely and free its slot. */
static void gui_window_destroy(int id)
{
    if (id < GUI_EXTRA_FIRST || id >= MAX_WINDOWS || !win_alive[id]) return;
    int pos = -1;
    for (int i = 0; i < z_order_count; i++) if (z_order[i] == id) { pos = i; break; }
    if (pos >= 0) {
        for (int i = pos; i < z_order_count - 1; i++) z_order[i] = z_order[i + 1];
        z_order_count--;
    }
    win_alive[id]     = 0;
    win_maximized[id] = 0;
    windows[id].flags = 0;
    if (drag_win   == id) drag_win   = -1;
    if (resize_win == id) resize_win = -1;
    if (active_window == id) gui_focus_topmost();
    g_terminal.redraw_needed = 1;
}

int gui_window_new_terminal(void)
{
    if (!g_gui_mode) return -1;
    int id = -1;
    for (int i = GUI_EXTRA_FIRST; i < MAX_WINDOWS; i++)
        if (!win_alive[i]) { id = i; break; }
    if (id < 0 || z_order_count >= MAX_WINDOWS) return -1;

    int n  = id - GUI_EXTRA_FIRST;
    int k  = n % 6;                                  /* cascade offset */
    int w  = 420, h = 240;
    int x  = DESK_X + 30 + 24 * k;
    int y  = DESK_Y + 24 + 20 * k;
    if (x + w > SCREEN_W) x = SCREEN_W - w;
    if (y + h > SCREEN_H) y = SCREEN_H - h;

    char title[16] = "Terminal  ";
    title[9] = (char)('0' + (n + 2));                /* "Terminal 2".. */
    title[10] = 0;
    gui_window_init(id, x, y, w, h, title, WIN_HAS_TERM);
    terminal_init(&g_extra_term[n]);
    terminal_puts(&g_extra_term[n], "LumaOS 5.0 - ", TERM_COL_INFO);
    terminal_puts(&g_extra_term[n], title, TERM_COL_INFO);
    terminal_newline(&g_extra_term[n]);
    terminal_newline(&g_extra_term[n]);

    win_alive[id] = 1;
    z_order[z_order_count++] = id;
    gui_window_focus(id);
    g_terminal.redraw_needed = 1;
    return id;
}

/* gui_fill_body — kept for window2.c / terminal_render. PRE-4: window
 * CONTENT is always opaque now (translucency moved to the title bar). */
void gui_fill_body(int id, int x, int y, int w, int h, unsigned char color)
{
    (void)id;
    vga_draw_rect(x, y, w, h, color);
}

/* ===== window chrome (shared by real windows and the modal write window) =====
 * Order matters for translucency: shadow, then the (opaque) body BELOW the
 * title bar, then the title bar blended over whatever is behind the window. */
#define WIN_R 6                        /* DAY57: window corner radius */

static void gui_draw_chrome(int ax, int ay, int aw, int ah, const char *title,
                            int active, int maximized, int grip)
{
    int r = maximized ? 0 : WIN_R;
    if (!maximized)
        gui_draw_shadow_r(ax, ay, aw, ah, r);

    unsigned char bc = active ? (unsigned char)COL_WIN_BORDER
                              : (unsigned char)COL_PANEL_BORDER;
    unsigned char tc = active ? (unsigned char)COL_WIN_TITLE
                              : (unsigned char)COL_WIN_INACT;
    int rin = r > 0 ? r - 1 : 0;

    /* body: 1px outline + surface, BELOW the top bar, bottom corners rounded */
    gui_round_rect_ex(ax, ay + TITLEBAR_H - 1, aw, ah - (TITLEBAR_H - 1), r, bc, 0, 0, 1);
    gui_round_rect_ex(ax + 1, ay + TITLEBAR_H - 1, aw - 2, ah - (TITLEBAR_H - 1) - 1, rin,
                      COL_WIN_BODY, 0, 0, 1);

    /* top app bar. Opacity Sim ON: full width, blended over what is behind the
     * window (wallpaper / lower window). OFF: solid, with the 1px outline. */
    if (g_opacity_sim) {
        gui_round_rect_ex(ax, ay, aw, TITLEBAR_H - 1, r, tc, TITLE_ALPHA, 1, 0);
    } else {
        gui_round_rect_ex(ax, ay, aw, TITLEBAR_H - 1, r, bc, 0, 1, 0);
        gui_round_rect_ex(ax + 1, ay + 1, aw - 2, TITLEBAR_H - 2, rin, tc, 0, 1, 0);
    }
    vga_draw_hline(ax + 1, ay + TITLEBAR_H - 1, aw - 2, COL_PANEL_BORDER);   /* divider */

    /* title text (always solid) */
    unsigned char txt_col = active ? (unsigned char)COL_TEXT_PRIMARY
                                   : (unsigned char)COL_TEXT_SECONDARY;
    g_clip_w = aw - 8 - (3 * (WIN_BTN_W + 1) + 8);                /* DAY98c: stop before the traffic-light buttons */
    gui_text(ax + 8, GUI_TEXT_Y(ay, TITLEBAR_H), title, txt_col);
    g_clip_w = 0;

    /* ---- traffic-light discs (top-right), 12x12 hit boxes unchanged ---- */
    int bx = ax + aw - 2;
    bx -= WIN_BTN_W;
    int clx = bx, cly = ay + (TITLEBAR_H - WIN_BTN_H) / 2;
    unsigned char off = (unsigned char)COL_DGRAY;

    gui_fill_disc(clx + WIN_BTN_W / 2, cly + WIN_BTN_H / 2, WIN_BTN_W / 2 - 1, active ? (unsigned char)COL_BTN_CLOSE : off);
    if (active && g_hidpi) {                         /* DAY101: 16 px buttons -> 6x6 cross, 2 px strokes */
        for (int i = 0; i < 6; i++) {
            vga_draw_rect(clx + 5 + i, cly + 5 + i, 2, 1, COL_WHITE);
            vga_draw_rect(clx + 10 - i, cly + 5 + i, 2, 1, COL_WHITE);
        }
    } else if (active) {                             /* x */
        for (int i = 0; i < 4; i++) {
            vga_put_pixel(clx + 4 + i, cly + 4 + i, COL_WHITE);
            vga_put_pixel(clx + 7 - i, cly + 4 + i, COL_WHITE);
        }
    }

    bx -= WIN_BTN_W + 1;
    int mxbx = bx;
    gui_fill_disc(mxbx + WIN_BTN_W / 2, cly + WIN_BTN_H / 2, WIN_BTN_W / 2 - 1, active ? (unsigned char)COL_BTN_MAX : off);
    if (active && g_hidpi) {                         /* DAY101: 2 px outline square / two overlapped squares */
        if (maximized) {
            vga_draw_rect(mxbx + 6, cly + 4, 6, 2, COL_WHITE); vga_draw_rect(mxbx + 10, cly + 4, 2, 6, COL_WHITE);
            vga_draw_rect(mxbx + 4, cly + 6, 6, 2, COL_WHITE); vga_draw_rect(mxbx + 4, cly + 11, 6, 1, COL_WHITE);
            vga_draw_rect(mxbx + 4, cly + 6, 2, 6, COL_WHITE); vga_draw_rect(mxbx + 8, cly + 6, 2, 6, COL_WHITE);
        } else {
            vga_draw_rect(mxbx + 4, cly + 4, 8, 2, COL_WHITE); vga_draw_rect(mxbx + 4, cly + 10, 8, 2, COL_WHITE);
            vga_draw_rect(mxbx + 4, cly + 4, 2, 8, COL_WHITE); vga_draw_rect(mxbx + 10, cly + 4, 2, 8, COL_WHITE);
        }
    } else if (active) {
        if (maximized) {                             /* restore: two overlapped squares */
            vga_draw_hline(mxbx + 5, cly + 3, 4, COL_WHITE);
            vga_draw_vline(mxbx + 8, cly + 3, 4, COL_WHITE);
            vga_draw_hline(mxbx + 3, cly + 5, 4, COL_WHITE);
            vga_draw_hline(mxbx + 3, cly + 8, 4, COL_WHITE);
            vga_draw_vline(mxbx + 3, cly + 5, 4, COL_WHITE);
            vga_draw_vline(mxbx + 6, cly + 5, 4, COL_WHITE);
        } else {                                     /* maximize: one square */
            vga_draw_hline(mxbx + 3, cly + 3, 6, COL_WHITE);
            vga_draw_hline(mxbx + 3, cly + 8, 6, COL_WHITE);
            vga_draw_vline(mxbx + 3, cly + 3, 6, COL_WHITE);
            vga_draw_vline(mxbx + 8, cly + 3, 6, COL_WHITE);
        }
    }

    bx -= WIN_BTN_W + 1;
    int mnbx = bx;
    gui_fill_disc(mnbx + WIN_BTN_W / 2, cly + WIN_BTN_H / 2, WIN_BTN_W / 2 - 1, active ? (unsigned char)COL_BTN_MIN : off);
    if (active && g_hidpi)
        vga_draw_rect(mnbx + 4, cly + 10, 8, 2, COL_WHITE);
    else if (active)
        vga_draw_hline(mnbx + 3, cly + 8, 6, COL_WHITE);

    /* resize grip: three dots in the bottom-right corner (real windows only) */
    if (grip && !maximized) {
        int gx = ax + aw - 6, gy = ay + ah - 6;
        vga_draw_rect(gx,      gy,      2, 2, COL_RESIZE_HANDLE);
        vga_draw_rect(gx - 5,  gy,      2, 2, COL_RESIZE_HANDLE);
        vga_draw_rect(gx,      gy - 5,  2, 2, COL_RESIZE_HANDLE);
    }
}

/* Which title-bar button is at (x,y) of a window at (wx,wy) width ww?
 * 0 = none, 1 = close, 2 = maximize, 3 = minimize. */
static int chrome_button_at(int x, int y, int wx, int wy, int ww)
{
    int bx_right = wx + ww - 2;
    int clx  = bx_right - WIN_BTN_W;
    int mxbx = clx  - WIN_BTN_W - 1;
    int mnbx = mxbx - WIN_BTN_W - 1;
    int bdy = (TITLEBAR_H - WIN_BTN_H) / 2;
    if (y < wy + bdy || y >= wy + bdy + WIN_BTN_H) return 0;
    if (x >= clx  && x < clx  + WIN_BTN_W) return 1;
    if (x >= mxbx && x < mxbx + WIN_BTN_W) return 2;
    if (x >= mnbx && x < mnbx + WIN_BTN_W) return 3;
    return 0;
}

/* ===== Window draw ===== */
void gui_window_draw(int id)
{
    if (id < 0 || id >= MAX_WINDOWS) return;
    gui_window_t *w = &windows[id];
    if (!(w->flags & WIN_VISIBLE)) return;
    if (  w->flags & WIN_MINIMIZED) return;

    int ax = w->x, ay = w->y, aw = w->w, ah = w->h;
    gui_draw_chrome(ax, ay, aw, ah, w->title, id == active_window, win_maximized[id], 1);

    /* Terminal content area */
    if (w->flags & WIN_HAS_TERM) {
        terminal_t *tt = gui_terminal_of(id);
        if (tt) {
            g_render_win = id;
            terminal_render(tt, ax, ay, aw, ah);
        }
    }

    /* Settings content drawn by window2 */
    if (id == WIN_SETTINGS)
        gui_window2_settings_draw();

    /* Info content drawn by window2 -- inside the z-order-respecting
     * per-window pass, so it can never paint over a window above it. */
    if (id == WIN_INFO)
        gui_window2_info_draw();
}

/* ===== terminal_init ===== */
void terminal_init(terminal_t *t)
{
    for (int i = 0; i < TERM_BUF_ROWS; i++) {
        for (int j = 0; j < TERM_BUF_COLS; j++) {
            t->lines[i].text[j]  = ' ';
            t->lines[i].color[j] = TERM_COL_DEFAULT;
        }
        t->lines[i].len = 0;
    }
    t->total_lines   = 1;
    t->scroll_offset = 0;
    t->cur_col       = 0;
    t->input_len     = 0;
    t->input_cursor  = 0;
    t->history_count = 0;
    t->history_pos   = -1;
    t->cursor_blink  = 0;
    t->redraw_needed = 1;
    for (int i = 0; i <= TERM_INPUT_MAX; i++) t->input[i] = 0;
    for (int i = 0; i < TERM_HISTORY; i++)
        for (int j = 0; j < TERM_HIST_LEN; j++)
            t->history[i][j] = 0;
}

/* ===== terminal_newline (FIX DRV-1) ===== */
void terminal_newline(terminal_t *t)
{
    t->cur_col = 0;
    t->total_lines++;
    if (t->scroll_offset > 0) t->scroll_offset++;     /* DAY100: keep the scrolled-back view anchored while output arrives */

    if (t->total_lines >= TERM_BUF_ROWS) {
        for (int i = 0; i < TERM_BUF_ROWS - 1; i++) {
            for (int j = 0; j < TERM_BUF_COLS; j++) {
                t->lines[i].text[j]  = t->lines[i+1].text[j];
                t->lines[i].color[j] = t->lines[i+1].color[j];
            }
            t->lines[i].len = t->lines[i+1].len;
        }
        int last = TERM_BUF_ROWS - 1;
        for (int j = 0; j < TERM_BUF_COLS; j++) {
            t->lines[last].text[j]  = ' ';
            t->lines[last].color[j] = TERM_COL_DEFAULT;
        }
        t->lines[last].len = 0;
        t->total_lines = TERM_BUF_ROWS;
    }
    t->redraw_needed = 1;
}

void terminal_putchar(terminal_t *t, char c, unsigned char color)
{
    if (c == '\n') { terminal_newline(t); return; }
    if (c == '\r') { t->cur_col = 0; return; }
    if (c == '\b') {
        if (t->cur_col > 0) {
            t->cur_col--;
            int row = t->total_lines - 1;
            t->lines[row].text[t->cur_col]  = ' ';
            t->lines[row].color[t->cur_col] = TERM_COL_DEFAULT;
            if (t->lines[row].len > t->cur_col)
                t->lines[row].len = t->cur_col;
        }
        t->redraw_needed = 1; return;
    }
    if (c == '\t') {
        int nxt = (t->cur_col + 4) & ~3;
        while (t->cur_col < nxt && t->cur_col < TERM_BUF_COLS - 1)
            terminal_putchar(t, ' ', color);
        return;
    }
    int row = t->total_lines - 1;
    /* DAY99: do not split a multi-byte UTF-8 character across two stored lines (lead byte needs up to 4 bytes) */
    if (t->cur_col >= TERM_BUF_COLS - 1 || ((unsigned char)c >= 0xC0 && t->cur_col >= TERM_BUF_COLS - 4)) {
        terminal_newline(t); row = t->total_lines - 1;
    }
    t->lines[row].text[t->cur_col]  = c;
    t->lines[row].color[t->cur_col] = color;
    t->cur_col++;
    if (t->cur_col > t->lines[row].len) t->lines[row].len = t->cur_col;
    t->redraw_needed = 1;
}

void terminal_puts(terminal_t *t, const char *s, unsigned char color)
{
    while (*s) terminal_putchar(t, *s++, color);
}

void terminal_clear(terminal_t *t)
{
    for (int i = 0; i < TERM_BUF_ROWS; i++) {
        for (int j = 0; j < TERM_BUF_COLS; j++) {
            t->lines[i].text[j]  = ' ';
            t->lines[i].color[j] = TERM_COL_DEFAULT;
        }
        t->lines[i].len = 0;
    }
    t->total_lines = 1; t->scroll_offset = 0; t->cur_col = 0;
    t->redraw_needed = 1;
}

/* ===== terminal_scroll (NEW — wheel support) =====
 * delta_lines > 0 scrolls back into history (like PGUP),
 * delta_lines < 0 scrolls toward the live prompt (like PGDN). */
void terminal_scroll(terminal_t *t, int delta_lines)
{
    t->scroll_offset += delta_lines;
    int mx = t->total_lines * 8;                       /* DAY100: rows, not lines (wrapped lines take several); the renderer clamps exactly */
    if (mx < 0) mx = 0;
    if (t->scroll_offset > mx) t->scroll_offset = mx;
    if (t->scroll_offset < 0) t->scroll_offset = 0;
    t->redraw_needed = 1;
}

/* gui_build_prompt (DAY43): "IDE3/docs/ > " — same shape as kmain.c's
 * text_shell_prompt(), shared by the input row and the echoed command. */
static void gui_build_prompt(char *prompt)
{
    int n = 0;
    const char *mn = (vfs_root && vfs_root->fs) ? vfs_mount_name_of(vfs_root->fs) : (const char *)0;
    const char *cwd = shell_get_cwd();
    const char *seg = mn ? mn : "LumaOS";
    while (*seg && n < 12) prompt[n++] = *seg++;
    prompt[n++] = '/';
    if (cwd[0]) {
        int k = 0;
        while (cwd[k] && n < 30) prompt[n++] = cwd[k++];
        prompt[n++] = '/';
    }
    prompt[n++] = ' '; prompt[n++] = '>'; prompt[n++] = ' ';
    prompt[n] = 0;
}

/* ===== terminal_render =====
 *
 * DAY43 PRE-2 (②): "GUI 模式的 bash 能不能不让输入命令的在最下面，让它像
 * ubuntu bash / powershell / 这个系统的非 GUI 模式一样呢"
 *
 * BEFORE: the scrollback was drawn bottom-anchored and the prompt + input
 * line lived in a SEPARATE strip permanently glued to the bottom of the
 * window (separator line + input row), so with 3 lines of output the
 * prompt still sat ~30 rows below them.
 *
 * NOW: the input line is just the LAST LINE of the terminal, exactly as in
 * a real shell and in text_shell_run():
 *
 *     LumaOS 5.0
 *     IDE3/ > ls
 *     kday38.txt   0 bytes
 *     IDE3/ > _            <- directly under the last output line
 *
 * How it is built (nothing new is stored, it is a render-time layout):
 *
 *   - lines[0 .. total_lines-1] is the history, as before. The last entry
 *     lines[total_lines-1] is the "current" line; when a command finished
 *     (cur_col == 0 and it is empty) it is exactly where the next prompt
 *     goes. If a command left a half line behind (len > 0) the live line
 *     starts on the row after it.
 *   - The live line = prompt + t->input. It is laid out in the same
 *     visible_cols grid as the history, WRAPPING when it is longer than a
 *     row (up to 118 typed chars + prompt > 92 columns), so it occupies
 *     live_rows rows.
 *   - virtual_rows = base + live_rows (base = rows above the live line).
 *     The window shows the last visible_rows of it, shifted up by
 *     scroll_offset (wheel / PgUp). Until the screen is full that means
 *     "start at the top and grow downward" (the new behaviour); once full
 *     it scrolls, keeping the prompt on the last row (like bash).
 *   - The cursor is a 2 px bar at (prompt_len + input_cursor) in that grid,
 *     so LEFT/RIGHT/HOME/END and mid-line insertion still show up right.
 *
 * The old separator line / reserved 14 px strip are gone: the text area
 * now uses the whole client rectangle. */
/* DAY105: does the terminal hold any non-ASCII byte (history or input line)? */
static int term_has_high(const terminal_t *t)
{
    for (int v = 0; v <= t->total_lines && v < (int)(sizeof t->lines / sizeof t->lines[0]); v++)
        for (int i = 0; i < t->lines[v].len; i++) if ((unsigned char)t->lines[v].text[i] >= 0x80) return 1;
    for (int i = 0; i < t->input_len; i++) if ((unsigned char)t->input[i] >= 0x80) return 1;
    return 0;
}
/* ---- DAY99: CJK terminal layout (ui zh): 8x16 cells, an ASCII char = 1 cell, anything else = 2. Text is stored as UTF-8 bytes (one colour per
 * byte; the first byte's colour is used). A character never straddles two rows: when it does not fit it moves to the next row. ---- */
static int z_dec(const char *s, int len, int i, uint32_t *cp)
{
    unsigned char c = (unsigned char)s[i]; int n = 0; uint32_t v = c;
    if (c < 0x80) { *cp = c; return 1; }
    if      ((c & 0xE0) == 0xC0) { v = c & 0x1F; n = 1; }
    else if ((c & 0xF0) == 0xE0) { v = c & 0x0F; n = 2; }
    else if ((c & 0xF8) == 0xF0) { v = c & 0x07; n = 3; }
    else { *cp = 0xFFFD; return 1; }
    for (int k = 1; k <= n; k++) {
        if (i + k >= len || ((unsigned char)s[i + k] & 0xC0) != 0x80) { *cp = 0xFFFD; return k; }
        v = (v << 6) | ((unsigned char)s[i + k] & 0x3F);
    }
    if (v < (n == 1 ? 0x80u : n == 2 ? 0x800u : 0x10000u) || (v >= 0xD800u && v <= 0xDFFFu) || v > 0x10FFFFu) v = 0xFFFD;   /* DAY104 */
    *cp = v; return n + 1;
}
static int z_cells(uint32_t cp) { return cp < 0x80 ? (cp >= 32 ? 1 : 0) : 2; }
/* screen row / column where the character starting at byte `upto` is placed (upto >= len: the cursor position after the text) */
static void z_pos(const char *s, int len, int vc, int upto, int *prow, int *pcol)
{
    int row = 0, col = 0;
    for (int i = 0; i < len && i < upto; ) {
        uint32_t cp; int n = z_dec(s, len, i, &cp); int w = z_cells(cp);
        if (col + w > vc) { row++; col = 0; }
        col += w; i += n;
    }
    if (upto >= len && col + 1 > vc) { row++; col = 0; }
    *prow = row; *pcol = col;
}
static int z_rows(const char *s, int len, int vc) { int r, c; z_pos(s, len, vc, len, &r, &c); return r + 1; }
/* draw rows [row_lo, row_hi) of the text; row_lo lands on screen row `sr0` */
static void z_draw(const char *s, const unsigned char *colr, int len, int vc, int row_lo, int row_hi, int cx, int dy0)
{
    int row = 0, col = 0;
    for (int i = 0; i < len; ) {
        uint32_t cp; int n = z_dec(s, len, i, &cp); int w = z_cells(cp);
        if (col + w > vc) { row++; col = 0; }
        if (w && row >= row_lo && row < row_hi) vga_draw_cell_char(cx + col * 8, dy0 + (row - row_lo) * 16, cp, colr[i]);
        col += w; i += n;
    }
}

/* DAY107: a terminal records only the screen rows whose text, colour or cursor changed */
#define TROWS 128
static unsigned g_trow[MAX_WINDOWS][TROWS];
static unsigned term_hash(unsigned h, const char *s, const unsigned char *c, int n)
{
    for (int i = 0; i < n; i++) h = (((h ^ (unsigned char)s[i]) * 16777619u) ^ c[i]) * 16777619u;
    return h;
}
static void term_row(int row, unsigned h, int x, int y, int w, int rh)
{
    int id = g_render_win;
    if (id < 0 || id >= MAX_WINDOWS || row >= TROWS) { dirty_add(x, y, w, rh); return; }
    h = (h ^ (unsigned)(x * 31 + y * 1009 + w * 7 + rh)) * 16777619u;
    if (g_trow[id][row] != h) { g_trow[id][row] = h; dirty_add(x, y, w, rh); }
}

void terminal_render(terminal_t *t, int wx, int wy, int ww, int wh)
{
    int cx = wx + 2;
    int cy = wy + TITLEBAR_H + 1;
    int cw = ww - 6;
    int ch = wh - TITLEBAR_H - 4;
    if (cw <= 0 || ch <= 0) return;

    gui_fill_body(g_render_win, cx, cy, cw, ch, COL_TERM_BG);   /* PRE-3: opacity-aware */

    /* DAY99: CJK terminal (8x16 cells). DAY105: also in English mode while the terminal holds non-ASCII text (file names) */
    int z  = font14_ready() && (ui_is_zh() || term_has_high(t));
    int rh = z ? 16 : 9;
    int visible_rows = ch / rh;
    int visible_cols = cw / 8;
    if (visible_rows < 1 || visible_cols < 2) return;
    t->vis_rows = visible_rows;

    /* ---- live line (prompt + input) layout ---- */
    char prompt[40];
    gui_build_prompt(prompt);
    int pl       = (int)strlen(prompt);
    int live_len = pl + t->input_len;
    int live_rows = live_len / visible_cols + 1;     /* +1: room for the cursor */

    int cur_idx  = pl + t->input_cursor;
    int cur_row  = cur_idx / visible_cols;           /* cursor wraps with the text */
    int cur_col  = cur_idx % visible_cols;
    char live_s[40 + TERM_INPUT_MAX + 2]; unsigned char live_c[40 + TERM_INPUT_MAX + 2];
    if (z) {
        for (int k = 0; k < live_len; k++) {
            live_s[k] = k < pl ? prompt[k] : t->input[k - pl];
            live_c[k] = k < pl ? TERM_COL_PROMPT : COL_TEXT_PRIMARY;
        }
        live_rows = z_rows(live_s, live_len, visible_cols);
        z_pos(live_s, live_len, visible_cols, cur_idx, &cur_row, &cur_col);
    }
    if (cur_row >= live_rows) live_rows = cur_row + 1;

    int base = t->total_lines - 1;                   /* history lines above the live line */
    if (t->lines[base].len > 0) base++;              /* unfinished output line: prompt goes below it */

    /* DAY43 PRE-3 (③): a history line longer than the window is WRAPPED
     * over several screen rows (it used to be cut at visible_cols, which
     * hid the tail of a long `echo`). hist_rows = screen rows the history
     * needs at the CURRENT window width; recomputed every frame, so it
     * stays right while the window is resized. */
    int hist_rows = 0;
    for (int v = 0; v < base; v++) {
        int len = t->lines[v].len;
        hist_rows += z ? z_rows(t->lines[v].text, len, visible_cols)
                       : (len <= visible_cols) ? 1 : (len + visible_cols - 1) / visible_cols;
    }
    int vrows = hist_rows + live_rows;

    /* clamp the scroll position to what actually exists */
    int max_sc = vrows - visible_rows;
    if (max_sc < 0) max_sc = 0;
    if (t->scroll_offset > max_sc) t->scroll_offset = max_sc;

    int start = vrows - visible_rows - t->scroll_offset;
    if (start < 0) start = 0;

    int screen_row = 0;
    int r = 0;                                       /* virtual row of the line being walked */

    /* ---- history (wrapped) ---- */
    for (int v = 0; v < base && screen_row < visible_rows; v++) {
        int len = t->lines[v].len;
        int n = z ? z_rows(t->lines[v].text, len, visible_cols) : (len <= visible_cols) ? 1 : (len + visible_cols - 1) / visible_cols;
        if (r + n <= start) { r += n; continue; }    /* wholly above the window */
        if (z) {
            int lo = start > r ? start - r : 0, hi = n;
            if (hi - lo > visible_rows - screen_row) hi = lo + visible_rows - screen_row;
            z_draw(t->lines[v].text, t->lines[v].color, len, visible_cols, lo, hi, cx, cy + screen_row * rh);
            for (int k = lo; k < hi; k++)
                term_row(screen_row + k - lo, term_hash((unsigned)k, t->lines[v].text, t->lines[v].color, len), cx, cy + (screen_row + k - lo) * rh, cw, rh);
            screen_row += hi - lo; r += n; continue;
        }
        for (int k = 0; k < n && screen_row < visible_rows; k++) {
            if (r + k < start) continue;
            int from = k * visible_cols;
            int to   = from + visible_cols;
            if (to > len) to = len;
            int dy = cy + screen_row * 9;
            term_row(screen_row, term_hash(1, t->lines[v].text + from, t->lines[v].color + from, to - from), cx, dy, cw, 9);
            for (int col = from; col < to; col++) {
                char c = t->lines[v].text[col];
                if (c >= 32 && c <= 126)
                    vga_draw_char(cx + (col - from) * 8, dy, c, t->lines[v].color[col]);
            }
            screen_row++;
        }
        r += n;
    }

    /* ---- live line (wrapped) ---- */
    if (z) {
        int lo = start > hist_rows ? start - hist_rows : 0, hi = live_rows;
        if (hi - lo > visible_rows - screen_row) hi = lo + visible_rows - screen_row;
        z_draw(live_s, live_c, live_len, visible_cols, lo, hi, cx, cy + screen_row * rh);
        for (int k = lo; k < hi; k++) {
            unsigned h = term_hash((unsigned)k, live_s, live_c, live_len);
            if (k == cur_row && gui_blink_on() && t->scroll_offset == 0) h = (h ^ (unsigned)(cur_col + 1)) * 16777619u;
            term_row(screen_row + k - lo, h, cx, cy + (screen_row + k - lo) * rh, cw, rh);
        }
        if (cur_row >= lo && cur_row < hi && gui_blink_on() && t->scroll_offset == 0)
            vga_draw_rect(cx + cur_col * 8, cy + (screen_row + cur_row - lo) * rh, 2, 16, COL_TERM_CUR);
        screen_row += hi - lo;
    }
    for (int lr = 0; !z && lr < live_rows && screen_row < visible_rows; lr++) {
        if (hist_rows + lr < start) continue;
        int dy   = cy + screen_row * 9;
        int from = lr * visible_cols;
        int to   = from + visible_cols;
        if (to > live_len) to = live_len;
        for (int k = from; k < to; k++) {
            char c; unsigned char colr;
            if (k < pl) { c = prompt[k];        colr = TERM_COL_PROMPT; }
            else        { c = t->input[k - pl]; colr = COL_TEXT_PRIMARY; }
            if (c >= 32 && c <= 126)
                vga_draw_char(cx + (k - from) * 8, dy, c, colr);
        }
        {
            unsigned h = 3;
            for (int k = from; k < to; k++) h = (h ^ (unsigned char)(k < pl ? prompt[k] : t->input[k - pl])) * 16777619u + (k < pl);
            if (lr == cur_row && gui_blink_on() && t->scroll_offset == 0) h = (h ^ (unsigned)(cur_col + 1)) * 16777619u;
            term_row(screen_row, h, cx, dy, cw, 9);
        }
        /* blinking cursor bar on the row it falls on */
        if (lr == cur_row && gui_blink_on() && t->scroll_offset == 0)
            vga_draw_rect(cx + cur_col * 8, dy, 2, 8, COL_TERM_CUR);
        screen_row++;
    }

    for (int k = screen_row; k < visible_rows; k++) term_row(k, 5, cx, cy + k * rh, cw, rh);     /* DAY107: blank rows */
    {   /* DAY107: scrollbar */
        static unsigned sb[MAX_WINDOWS];
        unsigned h = ((unsigned)vrows * 4099u + (unsigned)start) * 16777619u + (unsigned)(wx + ww + cy * 7 + ch * 131);
        if (g_render_win >= 0 && g_render_win < MAX_WINDOWS && sb[g_render_win] != h) { sb[g_render_win] = h; dirty_add(wx + ww - 4, cy, 3, ch); }
    }

    /* ---- scrollbar (over the whole virtual buffer incl. the live line) ---- */
    if (vrows > visible_rows) {
        int sbx = wx + ww - 4;
        vga_draw_rect(sbx, cy, 3, ch, COL_SCROLLBAR);
        int th = (visible_rows * ch) / vrows;
        if (th < 3) th = 3;
        int ty = cy + (start * ch) / vrows;
        if (ty + th > cy + ch) ty = cy + ch - th;
        vga_draw_rect(sbx, ty, 3, th, COL_SCROLLTHM);
    }

    t->redraw_needed = 0;
}

/* ===== terminal_handle_key ===== */
static void history_push(terminal_t *t, const char *cmd)
{
    if (!cmd[0]) return;
    int slot = t->history_count % TERM_HISTORY;
    int ci = 0;
    while (cmd[ci] && ci < TERM_HIST_LEN-1) { t->history[slot][ci]=cmd[ci]; ci++; }
    t->history[slot][ci] = 0;
    t->history_count++;
}

static void history_load(terminal_t *t)
{
    if (t->history_pos < 0) {
        t->input[0]=0; t->input_len=0; t->input_cursor=0;
        t->redraw_needed=1; return;
    }
    int idx = (t->history_count - 1 - t->history_pos) % TERM_HISTORY;
    if (idx < 0) idx += TERM_HISTORY;
    int ci = 0;
    while (t->history[idx][ci] && ci < TERM_INPUT_MAX)
        { t->input[ci]=t->history[idx][ci]; ci++; }
    t->input[ci]=0; t->input_len=ci; t->input_cursor=ci;
    t->redraw_needed=1;
}

void terminal_handle_key(terminal_t *t, unsigned char key)
{
    /* Any recognised key always forces a redraw at the end of this
     * function (see bottom) so a keypress can never be silently lost
     * even if a future edit forgets to set redraw_needed in a branch. */
    if (key == KEY_UP) {
        if (t->history_count > 0 && t->history_pos < t->history_count-1)
            { t->history_pos++; history_load(t); }
        goto done;
    }
    if (key == KEY_DOWN) {
        if      (t->history_pos > 0) { t->history_pos--; history_load(t); }
        else if (t->history_pos == 0){ t->history_pos=-1; history_load(t); }
        goto done;
    }
    if (key == KEY_LEFT) {
        if (t->input_cursor > 0) t->input_cursor--;
        goto done;
    }
    if (key == KEY_RIGHT) {
        if (t->input_cursor < t->input_len) t->input_cursor++;
        goto done;
    }
    if (key == KEY_PGUP) {
        terminal_scroll(t, t->vis_rows > 2 ? t->vis_rows - 1 : 5);
        goto done;
    }
    if (key == KEY_PGDN) {
        terminal_scroll(t, -(t->vis_rows > 2 ? t->vis_rows - 1 : 5));
        goto done;
    }
    if (key == KEY_HOME){ t->input_cursor=0; goto done; }
    if (key == KEY_END) { t->input_cursor=t->input_len; goto done; }
    if (key == KEY_DEL) {
        t->scroll_offset = 0;                 /* PRE-2: editing snaps back to the prompt */
        if (t->input_cursor < t->input_len) {
            for (int i=t->input_cursor; i<t->input_len-1; i++)
                t->input[i]=t->input[i+1];
            t->input_len--; t->input[t->input_len]=0;
        }
        goto done;
    }
    /* Ctrl+L = clear */
    if (key == KEY_CTRL_L) { terminal_clear(t); goto done; }
    /* Ctrl+U = kill line */
    if (key == KEY_CTRL_U) {
        t->input[0]=0; t->input_len=0; t->input_cursor=0;
        goto done;
    }
    /* Ctrl+A = beginning of line */
    if (key == KEY_CTRL_A) { t->input_cursor=0; goto done; }
    /* Ctrl+E = end of line */
    if (key == KEY_CTRL_E) { t->input_cursor=t->input_len; goto done; }

    if (key == '\n' || key == '\r') {
        { char pr[40]; gui_build_prompt(pr); terminal_puts(t, pr, TERM_COL_PROMPT); }
        terminal_puts(t, t->input, TERM_COL_CMD);
        terminal_newline(t);
        history_push(t, t->input);
        /* PRE-4: run a COPY and empty the input line first. A long-running
         * command (the `write` window) keeps the GUI repainting from inside
         * run_command; with the input still in place the live prompt row
         * showed the command a second time under its own echo. */
        char cmdcopy[TERM_INPUT_MAX + 1];
        { int n = 0; while (t->input[n] && n < TERM_INPUT_MAX) { cmdcopy[n] = t->input[n]; n++; } cmdcopy[n] = 0; }
        for (int i=0; i<=TERM_INPUT_MAX; i++) t->input[i]=0;
        t->input_len=0; t->input_cursor=0;
        terminal_run_command(t, cmdcopy);
        /* DAY43 PRE-2: the prompt now follows the output on the next row,
         * so a command that ended without '\n' must not leave the prompt
         * glued to its last word. */
        if (t->cur_col != 0) terminal_newline(t);
        for (int i=0; i<=TERM_INPUT_MAX; i++) t->input[i]=0;
        t->input_len=0; t->input_cursor=0;
        t->history_pos=-1; t->scroll_offset=0;
        goto done;
    }
    if (key == '\b' || key == KEY_BS) {
        t->scroll_offset = 0;
        if (t->input_cursor > 0) {
            for (int i=t->input_cursor-1; i<t->input_len-1; i++)
                t->input[i]=t->input[i+1];
            t->input_len--; t->input_cursor--;
            t->input[t->input_len]=0;
        }
        goto done;
    }
    if (key >= 32 && key <= 126 && t->input_len < TERM_INPUT_MAX) {
        t->scroll_offset = 0;
        for (int i=t->input_len; i>t->input_cursor; i--)
            t->input[i]=t->input[i-1];
        t->input[t->input_cursor]=(char)key;
        t->input_len++; t->input_cursor++;
        t->input[t->input_len]=0;
    }

done:
    t->redraw_needed = 1;
}

/* ===== gui_init ===== */
/* Period 2: boot splash (logo + bar), shown for about a second before the desktop. The bar is decoration: the system is
 * already loaded when graphics mode comes up. Uses only primitives and the 8x8 font, so it needs no language or font files. */
const unsigned char *font_glyph(char c);      /* kernel/lib/font.c */
#define SPLASH_MS 1000
static void splash_text(int x, int y, const char *s, int scale, unsigned char col)
{
    for (; *s; s++, x += 8 * scale) {
        const unsigned char *g = font_glyph(*s);
        if (!g) continue;
        for (int r = 0; r < 8; r++)
            for (int c = 0; c < 8; c++)
                if (g[r] & (0x80 >> c)) vga_draw_rect(x + c * scale, y + r * scale, scale, scale, col);
    }
}
void gui_boot_splash(void)
{
    int cx = SCREEN_W / 2, cy = SCREEN_H / 2, bw = 240, bx = cx - bw / 2, by = cy + 70;
    vga_clear_screen(COL_BLACK);
    vga_draw_rect(cx - 32, cy - 90, 64, 64, COL_BLUE);                 /* logo tile with an L */
    vga_draw_rect(cx - 16, cy - 76, 10, 38, COL_WHITE);
    vga_draw_rect(cx - 16, cy - 46, 34, 10, COL_WHITE);
    splash_text(cx - 6 * 8 * 4 / 2, cy, "LumaOS", 4, COL_WHITE);
    uint32_t t0 = clock_ms(), dt = 0;
    while (dt < SPLASH_MS) {
        vga_draw_rect(bx, by, bw, 6, COL_DGRAY);
        vga_draw_rect(bx, by, (int)((uint32_t)bw * dt / SPLASH_MS), 6, COL_BLUE);
        vga_flip();
        uint32_t next = dt + 40;
        do { dt = clock_ms() - t0; } while (dt < next);
    }
    dirty_all();                                                       /* the first desktop frame redraws everything */
}

void gui_init(void)
{
    gui_set_palette();

    for (int i = 0; i < MAX_WINDOWS; i++) {
        windows[i].flags  = 0;
        windows[i].title[0] = 0;
        win_maximized[i]  = 0;
        win_alive[i]      = 0;
    }
    win_alive[WIN_TERMINAL] = win_alive[WIN_INFO] = win_alive[WIN_SETTINGS] = 1;

    /* Z-ORDER: initial order back→front: Settings, Info, Terminal.
     * Only the 3 fixed apps are live at start (PRE-3: extra terminals are
     * appended to z_order when created). */
    z_order[0] = WIN_SETTINGS;
    z_order[1] = WIN_INFO;
    z_order[2] = WIN_TERMINAL;
    z_order_count = 3;

    /* Window 0: Terminal — covers most of desktop */
    gui_window_init(WIN_TERMINAL,
                    DESK_X + 4, DESK_Y + 4,
                    DESK_W - 8,
                    DESK_H - 8,
                    "Terminal", WIN_HAS_TERM);
    terminal_init(&g_terminal);
    terminal_puts(&g_terminal, "LumaOS 5.0\n", TERM_COL_INFO);
    terminal_puts(&g_terminal, !ui_is_zh() ? "Type 'help' for commands.\n"          /* Period 1 */
                  : !strcmp(font24_charset(), "zh-TW") ? "輸入 help 檢視指令。\n" : "输入 help 查看命令。\n", TERM_COL_DEFAULT);
    terminal_newline(&g_terminal);

    /* Window 1: Info — initialised by window2, starts hidden */
    gui_window2_init();

    /* Window 2: Settings — starts hidden */
    gui_window2_settings_init();

    /* Ids GUI_EXTRA_FIRST.. are the dynamic Terminal slots (PRE-3): empty
     * until gui_window_new_terminal() fills them. */

    /* Dock items (DAY77f): the single launcher. win_id >= 0 = a window; DOCK_ACT_* = run a .sw program. Positions are
     * set by gui_dock_layout() for the current dock side. Labels double as tooltips. */
    static const char *dock_labels[DOCK_APPS] = { "Terminal", "Files", "Text Editor", "Info", "Settings" };
    static const int   dock_wins[DOCK_APPS]   = { WIN_TERMINAL, DOCK_ACT_FILES, DOCK_ACT_TEXT, DOCK_ACT_INFO, WIN_SETTINGS };
    static const int   dock_icons[DOCK_APPS]  = { ICON_TERM, ICON_FILES, ICON_TEXT, ICON_INFO, ICON_SET };
    for (int i = 0; i < DOCK_APPS; i++) {
        dock_items[i].app_id = dock_icons[i];             /* app_id == ICON_* kind */
        dock_items[i].win_id = dock_wins[i];
        int k = 0;
        while (dock_labels[i][k] && k < 15) { dock_items[i].label[k] = dock_labels[i][k]; k++; }
        dock_items[i].label[k] = 0;
    }
    gui_dock_layout();

    /* Desktop icons (optional, Settings -> Show Desktop Icons; off by default): same launcher entries as the dock. */
    static const char *desk_labels[4] = { "Terminal", "Files", "Info", "Settings" };
    static const int   desk_wins[4]   = { WIN_TERMINAL, DOCK_ACT_FILES, DOCK_ACT_INFO, WIN_SETTINGS };
    static const int   desk_kinds[4]  = { ICON_TERM, ICON_FILES, ICON_INFO, ICON_SET };
    desk_icon_count = 0;
    for (int i = 0; i < 4; i++) {
        desk_icon_t *ic = &desk_icons[desk_icon_count++];
        ic->x       = DESK_X + 20;
        ic->y       = DESK_Y + 14 + i * (DESK_ICON_SZ + DESK_ICON_GAP + 14);
        ic->win_id  = desk_wins[i];
        ic->color   = (unsigned char)desk_kinds[i];
        ic->visible = 1;
        int k = 0;
        while (desk_labels[i][k] && k < 15) { ic->label[k] = desk_labels[i][k]; k++; }
        ic->label[k] = 0;
    }

    /* DAY77f: boot to a clean desktop - no window is open (the terminal is opened from the dock, the app menu or
     * Ctrl+T). The terminal object itself exists and collects output as before. */
    windows[WIN_TERMINAL].flags &= (unsigned char)~WIN_VISIBLE;
    active_window = -1;


    prev_mx=mouse_x; prev_my=mouse_y; prev_ml=0; prev_mr=0;
    drag_win=-1; resize_win=-1; popup_menu=0;

    shell_init();

    g_gui_mode = 1;   /* DAY43: from here on, screen output must go through the GUI */

    /* gui_init() does not loop itself — kmain's fallback loop calls
     * gui_refresh() repeatedly. This is intentional (keeps gui_init
     * a plain setup function), but is documented here explicitly so
     * it's never mistaken for a bug: if kmain's loop is ever removed,
     * a `for(;;) gui_refresh();` must be added at the end of this
     * function instead. */
}

/* ===== gui_draw_frame (DAY43: factored out of gui_refresh) ===== */

/* ---- modal window state (the `write` editor / its Y/N dialog) ----
 * A modal is a real window as far as the user can tell: title bar with
 * [_][ ][x], drag by the title, maximize/restore, minimize to a tab at the
 * bottom-left of the desktop. It is not in windows[]/z_order[] because its
 * owner (cmd_write) is blocked inside ONE shell_exec() call and drives it
 * through gui_modal_pump(); everything about it lives in this block. */
static int   modal_on = 0;
static int   modal_x, modal_y, modal_w, modal_h;
static int   modal_max = 0, modal_min = 0, modal_close_req = 0;
static int   modal_sx, modal_sy, modal_sw, modal_sh;      /* geometry to restore */
static int   modal_drag = 0, modal_dox = 0, modal_doy = 0;
static char  modal_title[48];
static void (*g_modal_draw)(int, int, int, int) = (void (*)(int,int,int,int))0;

#define MODAL_CHIP_H (g_hidpi ? 24 : 16)
/* the chip text: the title cut to `maxn` bytes on a UTF-8 boundary (DAY97/98) */
static void chip_label(const char *t, int maxn, char *buf)
{
    int n = 0;
    while (t[n] && n < maxn) { buf[n] = t[n]; n++; }
    if (t[n]) while (n > 0 && ((unsigned char)t[n] & 0xC0) == 0x80) n--;
    buf[n] = 0;
}
static void modal_chip_rect(int *x, int *y, int *w, int *h)
{
    char lb[34]; chip_label(modal_title, 30, lb);
    *w = gui_text_w(lb) + 28; *h = MODAL_CHIP_H;
    *x = DESK_X + 8; *y = DESK_Y + DESK_H - MODAL_CHIP_H - 6;
}

void gui_modal_open(const char *title, int w, int h,
                    void (*draw)(int cx, int cy, int cw, int ch))
{
    if (w > DESK_W) w = DESK_W;
    if (h > DESK_H) h = DESK_H;
    modal_w = w; modal_h = h;
    modal_x = DESK_X + (DESK_W - w) / 2;
    modal_y = DESK_Y + (DESK_H - h) / 2;
    modal_max = modal_min = modal_close_req = modal_drag = 0;
    int i = 0;
    while (title[i] && i < 47) { modal_title[i] = title[i]; i++; }
    modal_title[i] = 0;
    g_modal_draw = draw;
    modal_on = 1;
    g_terminal.redraw_needed = 1;
}

void gui_modal_close(void)
{
    modal_on = 0; modal_max = modal_min = modal_close_req = modal_drag = 0;
    g_modal_draw = (void (*)(int,int,int,int))0;
    g_terminal.redraw_needed = 1;
}

int gui_modal_active(void)    { return modal_on; }
int gui_modal_minimized(void) { return modal_on && modal_min; }
int gui_modal_take_close(void){ int r = modal_close_req; modal_close_req = 0; return r; }

static void modal_toggle_max(void)
{
    if (!modal_max) {
        modal_sx = modal_x; modal_sy = modal_y; modal_sw = modal_w; modal_sh = modal_h;
        modal_x = DESK_X; modal_y = DESK_Y; modal_w = DESK_W; modal_h = DESK_H;
        modal_max = 1;
    } else {
        modal_x = modal_sx; modal_y = modal_sy; modal_w = modal_sw; modal_h = modal_sh;
        modal_max = 0;
    }
}

/* Returns 1 when the modal consumed the mouse event. While it is
 * minimized only its tab is claimed, the rest of the desktop stays usable. */
static int modal_mouse(int x, int y, int left, int click)
{
    if (!modal_on) return 0;

    if (modal_drag) {
        if (left) {
            int nx = x - modal_dox, ny = y - modal_doy;
            if (nx < DESK_X) nx = DESK_X;
            if (ny < DESK_Y) ny = DESK_Y;
            if (nx + modal_w > SCREEN_W)  nx = SCREEN_W  - modal_w;
            if (ny + modal_h > SCREEN_H)  ny = SCREEN_H  - modal_h;
            modal_x = nx; modal_y = ny;
            g_terminal.redraw_needed = 1;
            return 1;
        }
        modal_drag = 0;
    }

    if (modal_min) {
        int cx, cy, cw, ch; modal_chip_rect(&cx, &cy, &cw, &ch);
        if (click && x >= cx && x < cx + cw && y >= cy && y < cy + ch) {
            modal_min = 0;
            g_terminal.redraw_needed = 1;
            return 1;
        }
        return 0;
    }

    if (click && x >= modal_x && x < modal_x + modal_w &&
                 y >= modal_y && y < modal_y + modal_h) {
        int b = chrome_button_at(x, y, modal_x, modal_y, modal_w);
        if (b == 1)      modal_close_req = 1;
        else if (b == 2) modal_toggle_max();
        else if (b == 3) modal_min = 1;
        else if (y < modal_y + TITLEBAR_H) {
            if (modal_max) {                       /* drag a maximized window: restore under the cursor */
                int rw = modal_sw, rh = modal_sh;
                int rx = x - rw / 2;
                if (rx < DESK_X) rx = DESK_X;
                if (rx + rw > SCREEN_W) rx = SCREEN_W - rw;
                modal_x = rx; modal_y = y - TITLEBAR_H / 2;
                if (modal_y < DESK_Y) modal_y = DESK_Y;
                modal_w = rw; modal_h = rh; modal_max = 0;
            }
            modal_drag = 1; modal_dox = x - modal_x; modal_doy = y - modal_y;
        }
        g_terminal.redraw_needed = 1;
    }
    return 1;       /* modal: swallow everything else (clicks outside, moves) */
}

static void modal_draw(void)
{
    if (!modal_on) return;
    if (modal_min) {
        int cx, cy, cw, ch; modal_chip_rect(&cx, &cy, &cw, &ch);
        int hot = (g_fmx >= cx && g_fmx < cx + cw && g_fmy >= cy && g_fmy < cy + ch);
        gui_draw_shadow_r(cx, cy, cw, ch, 8);
        gui_round_rect(cx, cy, cw, ch, 8, COL_PANEL_BORDER);
        gui_round_rect(cx + 1, cy + 1, cw - 2, ch - 2, 7, hot ? COL_MENU_HILITE : COL_POPUP_BG);
        gui_fill_disc(cx + 9, cy + ch / 2, 3, COL_BTN_MIN);            /* "minimized" marker */
        char buf[34]; int n = 0;
        while (modal_title[n] && n < 30) { buf[n] = modal_title[n]; n++; }
        if (modal_title[n]) while (n > 0 && ((unsigned char)modal_title[n] & 0xC0) == 0x80) n--;
        buf[n] = 0;
        gui_text(cx + 18, GUI_TEXT_Y(cy, ch), buf, hot ? COL_MENU_HILITE_TEXT : COL_MENUTEXT);
        return;
    }
    gui_draw_chrome(modal_x, modal_y, modal_w, modal_h, modal_title, 1, modal_max, 0);
    if (g_modal_draw)
        g_modal_draw(modal_x + 2, modal_y + TITLEBAR_H + 1,
                     modal_w - 4, modal_h - TITLEBAR_H - 3);
}


/* ===================================================================================================================
 * DAY78a: 用户窗口（多个）。userwin.c 里每个用户程序最多开一个，这里管它们的外框：标题栏 [_][ ][x]、拖动、最大化、最小化成
 * 底部的小标签、叠放顺序和焦点。和 `write` 的模态窗口不同，它们不是模态：桌面、Dock、内置窗口照常响应点击；
 * 窗口内容（画布）和事件队列在 userwin.c，这里只通过回调画/送鼠标。用户窗口总是画在内置窗口之上（内置窗口在 windows[]/z_order[]
 * 里，没有并进同一个叠放序，是个已知限制）。
 * =================================================================================================================== */
#define UW_MAX 6
typedef struct {
    int used, x, y, w, h, max, min, close_req, drag, dox, doy, sx, sy, sw, sh, cdrag;
    char title[48];
    gui_uwin_draw_fn  draw;
    gui_uwin_mouse_fn mouse;
    gui_uwin_wheel_fn wheel;
} uw_t;
static uw_t uw[UW_MAX];
static int  uw_z[UW_MAX], uw_zn;                 /* 叠放顺序：下标 0 = 最底，uw_zn-1 = 最顶 */
typedef char uw_zs_size_check[(UW_MAX == 6) ? 1 : -1];

static void uw_take_focus(void)                  /* 用户窗口拿到键盘焦点：内置窗口都失去焦点（标题栏变灰） */
{
    active_window = -1;
    for (int i = 0; i < MAX_WINDOWS; i++) windows[i].flags &= (unsigned char)~WIN_ACTIVE;
}
static unsigned builtin_top_stamp(void)         /* 最上面可见、没最小化的内置窗口的戳 */
{
    unsigned m = 0;
    for (int i = 0; i < z_order_count; i++) {
        int id = z_order[i];
        if (id < 0 || id >= MAX_WINDOWS) continue;
        if (!(windows[id].flags & WIN_VISIBLE) || (windows[id].flags & WIN_MINIMIZED)) continue;
        if (win_zs[id] > m) m = win_zs[id];
    }
    return m;
}
static int builtin_covers(int x, int y, unsigned stamp)   /* 有没有比 stamp 更靠前的内置窗口盖住 (x,y) */
{
    for (int i = 0; i < z_order_count; i++) {
        int id = z_order[i];
        if (id < 0 || id >= MAX_WINDOWS) continue;
        if (!(windows[id].flags & WIN_VISIBLE) || (windows[id].flags & WIN_MINIMIZED)) continue;
        if (win_zs[id] <= stamp) continue;
        gui_window_t *w = &windows[id];
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h) return 1;
    }
    return 0;
}

static void uw_raise(int id)
{
    int at = -1;
    for (int i = 0; i < uw_zn; i++) if (uw_z[i] == id) at = i;
    if (at < 0 || at == uw_zn - 1) return;
    for (int i = at; i < uw_zn - 1; i++) uw_z[i] = uw_z[i + 1];
    uw_z[uw_zn - 1] = id;
    g_terminal.redraw_needed = 1;
}
static void uw_raise_focus(int id)               /* 提到最前并拿焦点（点击、Dock、新开） */
{
    uw_raise(id);
    uw_zs[id] = ++g_zstamp;
    uw_take_focus();
    g_terminal.redraw_needed = 1;
}
static unsigned gui_uwin_top_stamp(void)
{
    for (int i = uw_zn - 1; i >= 0; i--)
        if (!uw[uw_z[i]].min) return uw_zs[uw_z[i]];
    return 0;
}

int gui_uwin_focus(void)                          /* 最上面的、没最小化的用户窗口；没有 -1 */
{
    for (int i = uw_zn - 1; i >= 0; i--)
        if (!uw[uw_z[i]].min) return (uw_zs[uw_z[i]] >= builtin_top_stamp()) ? uw_z[i] : -1;   /* DAY85: 内置窗口更靠前 = 焦点在它那 */
    return -1;
}

int gui_uwin_open(const char *title, int w, int h, gui_uwin_draw_fn draw, gui_uwin_mouse_fn mouse, gui_uwin_wheel_fn wheel)
{
    int id = -1;
    for (int i = 0; i < UW_MAX; i++) if (!uw[i].used) { id = i; break; }
    if (id < 0) return -1;
    if (w > DESK_W) w = DESK_W;
    if (h > DESK_H) h = DESK_H;
    uw_t *u = &uw[id];
    memset(u, 0, sizeof *u);
    u->used = 1; u->w = w; u->h = h;
    int off = uw_zn * 26;                         /* 每多一个窗口错开一点，不会完全盖住前一个 */
    u->x = DESK_X + (DESK_W - w) / 2 + off - 26;
    u->y = DESK_Y + (DESK_H - h) / 2 + off - 26;
    if (u->x + w > DESK_X + DESK_W) u->x = DESK_X + DESK_W - w;
    if (u->y + h > DESK_Y + DESK_H) u->y = DESK_Y + DESK_H - h;
    if (u->x < DESK_X) u->x = DESK_X;
    if (u->y < DESK_Y) u->y = DESK_Y;
    int i = 0;
    while (title[i] && i < 47) { u->title[i] = title[i]; i++; }
    u->title[i] = 0;
    u->draw = draw; u->mouse = mouse; u->wheel = wheel;
    uw_z[uw_zn++] = id;
    uw_raise_focus(id);
    return id;
}

void gui_uwin_client_size(int id, int *cw, int *ch)
{
    *cw = uw[id].w - 4; *ch = uw[id].h - TITLEBAR_H - 3;
}

void gui_uwin_close(int id)
{
    if (id < 0 || id >= UW_MAX || !uw[id].used) return;
    uw[id].used = 0;
    int j = 0;
    for (int i = 0; i < uw_zn; i++) if (uw_z[i] != id) uw_z[j++] = uw_z[i];
    uw_zn = j;
    gui_focus_topmost();                          /* DAY85: 关掉后焦点交给现在最靠前的窗口（可能是内置窗口） */
    g_terminal.redraw_needed = 1;
}

int gui_uwin_take_close(int id) { int r = uw[id].close_req; uw[id].close_req = 0; return r; }

static const char *dock_uw_title(int win_id)
{
    if (win_id == DOCK_ACT_FILES) return "Explorer";
    if (win_id == DOCK_ACT_TEXT)  return "Textpad";
    if (win_id == DOCK_ACT_INFO)  return "About LumaOS";
    return (const char *)0;
}
static int uw_has_dock_icon(const char *title)
{
    static const int acts[3] = { DOCK_ACT_FILES, DOCK_ACT_TEXT, DOCK_ACT_INFO };
    for (int i = 0; i < 3; i++) { const char *t = dock_uw_title(acts[i]); if (strncmp(title, t, strlen(t)) == 0) return 1; }
    return 0;
}
static int uw_dock_state(const char *title, int *minimized, int *focused)
{
    int found = 0, fid = gui_uwin_focus();
    size_t n = strlen(title);
    *minimized = 0; *focused = 0;
    for (int i = 0; i < UW_MAX; i++) {
        if (!uw[i].used || strncmp(uw[i].title, title, n) != 0) continue;
        found = 1;
        if (!uw[i].min) *minimized = 0; else if (!*focused) *minimized = 1;
        if (i == fid) { *focused = 1; *minimized = 0; }
    }
    return found;
}
/* 最小化的窗口要不要在桌面底部画小标签：有 Dock 图标的不画（它们收进 Dock） */
static int uw_chip_shown(int id) { return uw[id].used && uw[id].min && !uw_has_dock_icon(uw[id].title); }

static void uw_chip_rect(int id, int *x, int *y, int *w, int *h)
{
    char lb[34]; chip_label(uw[id].title, 14, lb);
    int xx = DESK_X + 8;
    for (int i = 0; i < id; i++) {                 /* 前面已最小化的窗口的标签占掉的宽度 */
        if (uw_chip_shown(i)) {
            char l2[34]; chip_label(uw[i].title, 14, l2);
            xx += gui_text_w(l2) + 28 + 6;
        }
    }
    *w = gui_text_w(lb) + 28; *h = MODAL_CHIP_H; *x = xx; *y = DESK_Y + DESK_H - MODAL_CHIP_H - 6;
}

static void uw_toggle_max(int id)
{
    uw_t *u = &uw[id];
    if (!u->max) {
        u->sx = u->x; u->sy = u->y; u->sw = u->w; u->sh = u->h;
        u->x = DESK_X; u->y = DESK_Y; u->w = DESK_W; u->h = DESK_H; u->max = 1;
    } else {
        u->x = u->sx; u->y = u->sy; u->w = u->sw; u->h = u->sh; u->max = 0;
    }
    g_terminal.redraw_needed = 1;
}

/* 鼠标。返回 1 = 这次事件被用户窗口吃掉了。 */
static int uw_mouse(int x, int y, int left, int click)
{
    int btn = (left ? 1 : 0) | (mouse_right_button ? 2 : 0);
    for (int id = 0; id < UW_MAX; id++) {
        uw_t *u = &uw[id];
        if (!u->used) continue;
        if (u->drag) {                                    /* 拖动标题栏（鼠标出了窗口也继续） */
            if (left) {
                int nx = x - u->dox, ny = y - u->doy;
                if (nx < DESK_X) nx = DESK_X;
                if (ny < DESK_Y) ny = DESK_Y;
                if (nx + u->w > SCREEN_W) nx = SCREEN_W - u->w;
                if (ny + u->h > SCREEN_H) ny = SCREEN_H - u->h;
                u->x = nx; u->y = ny;
                g_terminal.redraw_needed = 1;
                return 1;
            }
            u->drag = 0;
        }
        if (u->cdrag) {                                   /* 在客户区按下后拖动：事件一直送，哪怕移出客户区 */
            if (u->mouse) u->mouse(id, x - (u->x + 2), y - (u->y + TITLEBAR_H + 1), btn);
            if (!left) u->cdrag = 0;
            return 1;
        }
    }
    if (y < MENUBAR_H || popup_menu || dock_contains(x, y)) return 0;   /* 顶栏、菜单、Dock 在窗口之上 */
    if (click) {
        for (int id = 0; id < UW_MAX; id++) {
            if (!uw_chip_shown(id)) continue;
            int cx, cy, cw, ch; uw_chip_rect(id, &cx, &cy, &cw, &ch);
            if (x >= cx && x < cx + cw && y >= cy && y < cy + ch) {
                uw[id].min = 0; uw_raise_focus(id);
                return 1;
            }
        }
    }
    for (int zi = uw_zn - 1; zi >= 0; zi--) {
        int id = uw_z[zi];
        uw_t *u = &uw[id];
        if (u->min) continue;
        if (x < u->x || x >= u->x + u->w || y < u->y || y >= u->y + u->h) continue;
        if (builtin_covers(x, y, uw_zs[id])) return 0;      /* DAY85: 这一点被更靠前的内置窗口（终端/设置）盖住：交给它 */
        if (click && (zi != uw_zn - 1 || gui_uwin_focus() != id)) { uw_raise_focus(id); }    /* 点到的窗口：提到最前并拿焦点 */
        int ccx = u->x + 2, ccy = u->y + TITLEBAR_H + 1, ccw = u->w - 4, cch = u->h - TITLEBAR_H - 3;
        if (x >= ccx && x < ccx + ccw && y >= ccy && y < ccy + cch) {
            if (click) u->cdrag = 1;
            if (u->mouse && (click || zi == uw_zn - 1 || left)) u->mouse(id, x - ccx, y - ccy, btn);
            return 1;
        }
        if (click) {
            int b = chrome_button_at(x, y, u->x, u->y, u->w);
            if (b == 1)      u->close_req = 1;
            else if (b == 2) uw_toggle_max(id);
            else if (b == 3) { u->min = 1; gui_focus_topmost(); g_terminal.redraw_needed = 1; }
            else if (y < u->y + TITLEBAR_H) {
                if (u->max) {                              /* 拖最大化的窗口：先还原，放在光标下 */
                    int rw = u->sw, rh = u->sh, rx = x - rw / 2;
                    if (rx < DESK_X) rx = DESK_X;
                    if (rx + rw > SCREEN_W) rx = SCREEN_W - rw;
                    u->x = rx; u->y = y - TITLEBAR_H / 2;
                    if (u->y < DESK_Y) u->y = DESK_Y;
                    u->w = rw; u->h = rh; u->max = 0;
                }
                u->drag = 1; u->dox = x - u->x; u->doy = y - u->y;
            }
            g_terminal.redraw_needed = 1;
        }
        return 1;
    }
    return 0;
}

/* 滚轮：送给鼠标下面最上层的用户窗口。返回 1 = 有人要。 */
int gui_uwin_wheel(int delta)
{
    for (int zi = uw_zn - 1; zi >= 0; zi--) {
        int id = uw_z[zi];
        uw_t *u = &uw[id];
        if (u->min) continue;
        int ccx = u->x + 2, ccy = u->y + TITLEBAR_H + 1, ccw = u->w - 4, cch = u->h - TITLEBAR_H - 3;
        if (mouse_x >= ccx && mouse_x < ccx + ccw && mouse_y >= ccy && mouse_y < ccy + cch) {
            if (builtin_covers(mouse_x, mouse_y, uw_zs[id])) return 0;
            if (u->wheel) u->wheel(id, mouse_x - ccx, mouse_y - ccy, delta < 0 ? 1 : -1);
            return 1;
        }
    }
    return 0;
}

static void uw_draw_one(int id, int top)
{
    uw_t *u = &uw[id];
    gui_draw_chrome(u->x, u->y, u->w, u->h, u->title, id == top, u->max, 0);
    if (u->draw) u->draw(id, u->x + 2, u->y + TITLEBAR_H + 1, u->w - 4, u->h - TITLEBAR_H - 3);
}

static void uw_draw_chips(void)                    /* 最小化的窗口：桌面底部的标签，总在窗口之上 */
{
    for (int zi = 0; zi < uw_zn; zi++) {
        int id = uw_z[zi];
        uw_t *u = &uw[id];
        if (!uw_chip_shown(id)) continue;
        int cx, cy, cw, ch; uw_chip_rect(id, &cx, &cy, &cw, &ch);
        int hot = (g_fmx >= cx && g_fmx < cx + cw && g_fmy >= cy && g_fmy < cy + ch);
        gui_draw_shadow_r(cx, cy, cw, ch, 8);
        gui_round_rect(cx, cy, cw, ch, 8, COL_PANEL_BORDER);
        gui_round_rect(cx + 1, cy + 1, cw - 2, ch - 2, 7, hot ? COL_MENU_HILITE : COL_POPUP_BG);
        gui_fill_disc(cx + 9, cy + ch / 2, 3, COL_BTN_MIN);
        char buf[16]; int n = 0;
        while (u->title[n] && n < 14) { buf[n] = u->title[n]; n++; }
        if (u->title[n]) while (n > 0 && ((unsigned char)u->title[n] & 0xC0) == 0x80) n--;
        buf[n] = 0;
        gui_text(cx + 18, GUI_TEXT_Y(cy, ch), buf, hot ? COL_MENU_HILITE_TEXT : COL_MENUTEXT);
    }
}

/* DAY85: 内置窗口和用户窗口按叠放戳合并着画（戳小的先画 = 在下面） */
static void draw_windows_merged(void)
{
    int top = gui_uwin_focus();
    int bi = 0, ui = 0;
    for (;;) {
        while (ui < uw_zn && uw[uw_z[ui]].min) ui++;
        int have_b = bi < z_order_count, have_u = ui < uw_zn;
        if (!have_b && !have_u) break;
        int take_b = have_b && (!have_u || win_zs[z_order[bi] < 0 || z_order[bi] >= MAX_WINDOWS ? 0 : z_order[bi]] < uw_zs[uw_z[ui]]);
        if (take_b) {
            int wid = z_order[bi++];
            if (wid >= 0 && wid < MAX_WINDOWS) gui_window_draw(wid);
        } else {
            uw_draw_one(uw_z[ui++], top);
        }
    }
    uw_draw_chips();
}

/* 分辨率 / Dock 位置变了：窗口别跑到桌面外面去 */
static void uw_refit(void)
{
    for (int id = 0; id < UW_MAX; id++) {
        uw_t *u = &uw[id];
        if (!u->used) continue;
        if (u->max) { u->x = DESK_X; u->y = DESK_Y; u->w = DESK_W; u->h = DESK_H; }
        else gui_fit_rect(&u->x, &u->y, &u->w, &u->h);
    }
}

/* ===== DAY107: record what changed since the previous frame =====
 * Window state is compared in one place. Anything not understood marks the whole screen (doc/dirty-rect.md). */
#define DIRTY_PAD 8                                   /* shadows reach a few px outside the window */
typedef struct { int on, x, y, w, h; unsigned title; } dsnap_t;
static struct { uint32_t frames, full, missed, area_k, partial, bad_rows, flip_bad; } g_dst;
static unsigned char g_uw_marked[UW_MAX];

void gui_uwin_mark(int id) { if (id >= 0 && id < UW_MAX) g_uw_marked[id] = 1; }

static unsigned dhash(unsigned h, unsigned v) { return (h ^ v) * 16777619u; }
static void dirty_win(const dsnap_t *s) { dirty_add(s->x - DIRTY_PAD, s->y - DIRTY_PAD, s->w + 2 * DIRTY_PAD, s->h + 2 * DIRTY_PAD); }
static int in_title(const dsnap_t *s, int x, int y) { return s->on && x >= s->x && x < s->x + s->w && y >= s->y && y < s->y + TITLEBAR_H + 2; }

static void dirty_collect(int mx, int my)
{
    static dsnap_t pw[MAX_WINDOWS + UW_MAX];
    static unsigned prev_set, prev_cfg;
    static int pmx, pmy, pbtn, ppop, pmodal;
    dsnap_t cur[MAX_WINDOWS + UW_MAX];
    unsigned set = 2166136261u, cfg = 2166136261u;
    int minimized = 0;

    for (int i = 0; i < MAX_WINDOWS + UW_MAX; i++) {
        dsnap_t *c = &cur[i];
        const char *t = "";
        if (i < MAX_WINDOWS) {
            gui_window_t *w = &windows[i];
            c->on = (w->flags & WIN_VISIBLE) && !(w->flags & WIN_MINIMIZED);
            c->x = w->x; c->y = w->y; c->w = w->w; c->h = w->h;
            if (w->flags & WIN_VISIBLE) { if (w->flags & WIN_MINIMIZED) minimized = 1; t = w->title; }
            set = dhash(set, w->flags);
            set = dhash(set, win_zs[i]);
        } else {
            uw_t *u = &uw[i - MAX_WINDOWS];
            c->on = u->used && !u->min;
            c->x = u->x; c->y = u->y; c->w = u->w; c->h = u->h;
            if (u->used) { if (u->min) minimized = 1; t = u->title; }
            set = dhash(set, (unsigned)(u->used * 2 + u->min));
            set = dhash(set, uw_zs[i - MAX_WINDOWS]);
        }
        c->title = 2166136261u;
        for (; *t; t++) c->title = dhash(c->title, (unsigned char)*t);
    }
    set = dhash(set, (unsigned)active_window);
    for (int i = 0; i < z_order_count; i++) set = dhash(set, (unsigned)z_order[i]);

    cfg = dhash(cfg, (unsigned)g_theme_light);  cfg = dhash(cfg, (unsigned)g_show_desktop_icons);
    cfg = dhash(cfg, (unsigned)g_dock_pos);     cfg = dhash(cfg, (unsigned)g_opacity_sim);
    cfg = dhash(cfg, (unsigned)g_hidpi);        cfg = dhash(cfg, (unsigned)ui_is_zh());
    cfg = dhash(cfg, (unsigned)SCREEN_W);      cfg = dhash(cfg, (unsigned)SCREEN_H);
    for (const char *t = ui_tr("Settings"); *t; t++) cfg = dhash(cfg, (unsigned char)*t);   /* zh-CN <-> zh-TW */

    int btn = mouse_left_button * 2 + mouse_right_button, moved = mx != pmx || my != pmy;
    if (set != prev_set || cfg != prev_cfg || btn || pbtn || popup_menu || ppop || modal_on || pmodal) dirty_all();
    if (moved) {
        dirty_add(pmx - 2, pmy - 2, 20, 26);
        dirty_add(mx - 2, my - 2, 20, 26);
        /* hover highlights: menu bar, dock, desktop icons, chips */
        if (mx < DESK_X || mx >= DESK_X + DESK_W || my < DESK_Y || my >= DESK_Y + DESK_H ||
            pmx < DESK_X || pmx >= DESK_X + DESK_W || pmy < DESK_Y || pmy >= DESK_Y + DESK_H ||
            g_show_desktop_icons || (minimized && (my >= DESK_Y + DESK_H - 40 || pmy >= DESK_Y + DESK_H - 40)))
            dirty_all();
    }

    for (int i = 0; i < MAX_WINDOWS + UW_MAX; i++) {
        dsnap_t *c = &cur[i], *p = &pw[i];
        if (c->on != p->on || c->x != p->x || c->y != p->y || c->w != p->w || c->h != p->h) {
            if (p->on) dirty_win(p);
            if (c->on) dirty_win(c);
        }
        if (c->title != p->title) { if (c->on) dirty_win(c); dirty_add(0, 0, SCREEN_W, MENUBAR_H + 2); }
        if (!c->on) continue;
        if (moved && (in_title(c, mx, my) || in_title(c, pmx, pmy))) dirty_win(c);      /* title bar buttons */
        if (i >= MAX_WINDOWS) {
            if (g_uw_marked[i - MAX_WINDOWS]) dirty_win(c);
        }                                   /* terminals record their changed rows in terminal_render() */
    }
    for (int i = 0; i < MAX_WINDOWS + UW_MAX; i++) pw[i] = cur[i];
    for (int i = 0; i < UW_MAX; i++) g_uw_marked[i] = 0;
    prev_set = set; prev_cfg = cfg;
    pmx = mx; pmy = my; pbtn = btn; ppop = popup_menu; pmodal = modal_on;
}

/* before the flip: verify, count, and start the next frame's list */
static void dirty_finish(void)
{
    g_dst.frames++;
    if (dirty_is_full()) g_dst.full++;
    g_dst.area_k += dirty_area() / 1000u;
    g_dst.missed += vga_dirty_missed(dirty_covers);
    dirty_reset(SCREEN_W, SCREEN_H);
}

void gui_dirty_stats(uint32_t *frames, uint32_t *full, uint32_t *area_k, uint32_t *missed)
{
    *frames = g_dst.frames; *full = g_dst.full; *area_k = g_dst.area_k; *missed = g_dst.missed;
}
void gui_dirty_stats_reset(void) { g_dst.frames = g_dst.full = g_dst.area_k = g_dst.missed = g_dst.partial = g_dst.bad_rows = g_dst.flip_bad = 0; }

static void draw_scene(int mx, int my)
{
    gui_draw_desktop();
    gui_draw_dock();

    /* Draw windows in Z-ORDER: index 0 = back, last = front.
     * Only the live z_order_count entries are ever drawn. */
    draw_windows_merged();                 /* DAY85: 内置窗口 + 用户窗口按叠放戳一起画 */
    gui_draw_dock_tooltip();               /* DAY85b: Dock 提示在所有窗口之上 */

    gui2_draw_overlay();
    gui_draw_menubar();
    modal_draw();                          /* DAY43: modal window / its tab on top */
    gui_draw_cursor(mx, my);
}

/* DAY108: redraw only the dirty rectangles. A terminal only knows which rows changed while it walks them, so a first
 * pass with an empty clip records them without writing a pixel. */
static int g_clip_on = 1, g_clip_check = 0;        /* check: 1 = redraw twice and compare, 2 = verify the partial flip */
static int g_partial_flip;                         /* DAY109: this frame may be flipped by rectangles */
static int g_bench;                                /* DAY110: 0 off, else the workload gui_bench() is timing */
static void draw_partial(int mx, int my)
{
    if (g_clip_on && !dirty_is_full()) {
        vga_set_clip(0, 0, 0, 0);
        draw_scene(mx, my);
    }
    if (!g_clip_on || dirty_is_full()) { vga_clear_clip(); draw_scene(mx, my); return; }
    int n = dirty_count();
    if (n > 4) {                       /* DAY111: each pass walks the whole scene, so many rectangles cost more than one full draw */
        vga_clear_clip(); draw_scene(mx, my);
        g_partial_flip = g_clip_check != 1;                    /* still flip by rectangles */
        return;
    }
    for (int i = 0; i < n; i++) {
        rect_t r = dirty_get(i);
        vga_set_clip(r.x, r.y, r.w, r.h);
        draw_scene(mx, my);
    }
    vga_clear_clip();
    if (dirty_is_full() || dirty_count() != n) { draw_scene(mx, my); return; }   /* something was added late: draw all */
    g_dst.partial++;
    g_partial_flip = g_clip_check != 1;
    if (g_clip_check == 1) {                              /* the partial result must equal a full redraw */
        static uint32_t h[1080];
        for (int y = 0; y < SCREEN_H && y < 1080; y++) h[y] = vga_row_hash(y);
        draw_scene(mx, my);
        for (int y = 0; y < SCREEN_H && y < 1080; y++) if (vga_row_hash(y) != h[y]) g_dst.bad_rows++;
    }
}

void gui_clip_set(int on, int check) { g_clip_on = on; g_clip_check = check; dirty_all(); }
void gui_clip_stats(uint32_t *partial, uint32_t *bad_rows) { *partial = g_dst.partial; *bad_rows = g_dst.bad_rows; }
uint32_t gui_flip_bad(void) { return g_dst.flip_bad; }
int gui_uwin_count(void) { int n = 0; for (int i = 0; i < UW_MAX; i++) n += uw[i].used != 0; return n; }   /* DAY112 */

static void gui_draw_frame(int mx, int my)
{
    dirty_collect(mx, my);
    if (g_bench) {                                 /* DAY110: replace what was collected by a fixed workload */
        dirty_reset(SCREEN_W, SCREEN_H);
        if (g_bench == 1) dirty_all();
        else {
            dirty_add(398, 298, 32, 26);                                                       /* 2: pointer move */
            if (g_bench == 3) dirty_add(60, 200, SCREEN_W - 80, 16);                           /* 3: one terminal row */
            if (g_bench == 4) for (int i = 0; i < 12; i++) dirty_add(80 + (i % 4) * 160, 60 + (i / 4) * 90, 24, 16);
        }
    }
    g_fmx = mouse_x; g_fmy = mouse_y; g_fblink = ((clock_ms() / GUI_BLINK_MS) & 1u) == 0; g_in_frame = 1;
    g_partial_flip = 0;
    draw_partial(mx, my);
    g_in_frame = 0;
    static int fr[DIRTY_MAX][4];
    int nr = g_partial_flip ? dirty_count() : 0;
    for (int i = 0; i < nr; i++) { rect_t r = dirty_get(i); fr[i][0] = r.x; fr[i][1] = r.y; fr[i][2] = r.w; fr[i][3] = r.h; }
    dirty_finish();
    if (!g_partial_flip || !vga_flip_rects((const int (*)[4])fr, nr)) vga_flip();
    else if (g_clip_check == 2) g_dst.flip_bad += vga_flip_bad();

    /* PRE-3: the frame is up to date — clear EVERY terminal's dirty flag.
     * (terminal_render() only clears the one it draws; with the main
     * Terminal closed, or extra terminals alive, stale flags would force a
     * repaint every single frame.) */
    g_terminal.redraw_needed = 0;
    for (int i = 0; i < MAX_WINDOWS - GUI_EXTRA_FIRST; i++)
        g_extra_term[i].redraw_needed = 0;
}

/* DAY110: time `frames` redraws of each workload (the pointer alternates, so every frame really changes pixels) */
void gui_bench(int frames, uint32_t us[4])
{
    uint32_t per_us = clock_tsc_khz() / 1000u;
    int on = g_clip_on, check = g_clip_check;
    g_clip_on = 1; g_clip_check = 0;
    for (int mode = 1; mode <= 4; mode++) {
        uint32_t total = 0;
        g_bench = mode;
        for (int i = -1; i < frames; i++) {          /* frame -1 is a warm-up */
            uint32_t a, b, hi;
            __asm__ volatile ("rdtsc" : "=a"(a), "=d"(hi));
            gui_draw_frame(400 + (i & 1) * 8, 300);
            __asm__ volatile ("rdtsc" : "=a"(b), "=d"(hi));
            if (i >= 0) total += (b - a) / (per_us ? per_us : 1u);
        }
        us[mode - 1] = total / (uint32_t)frames;
    }
    g_bench = 0; g_clip_on = on; g_clip_check = check;
    dirty_all();
}

/* One poll of the mouse: dispatch to gui_handle_mouse() when anything changed.
 * Shared by gui_refresh() and gui_modal_pump() so the modal window can be
 * dragged while `write` is blocked waiting for a key. */
static void gui_poll_mouse(void)
{
    int mx=mouse_x, my=mouse_y, ml=mouse_left_button, mr=mouse_right_button;
    if (mx!=prev_mx || my!=prev_my || ml!=prev_ml || mr!=prev_mr) {
        /* DAY78a: 处理点击时可能启动程序，程序的窗口循环又会回到这里（嵌套）。所以先把“现在”记成上一次，再处理；
         * 点击边沿（按下）用处理前的值 click_prev_left，这样同一次按下不会被嵌套的那次再处理一遍。 */
        click_prev_left = prev_ml;
        prev_mx=mx; prev_my=my; prev_ml=ml; prev_mr=mr;
        gui_handle_mouse(mx, my, ml, mr);
    }
}

/* ===== gui_refresh ===== */
static int frame_mx = -1, frame_my = -1;      /* 上一帧画出的光标位置：光标移动本身也要重绘 */
void gui_refresh(void)
{
    unsigned char key = keyboard_read();
    if (key) gui_handle_key(key);

    gui_poll_mouse();
    int mx = mouse_x, my = mouse_y;

    /* Scroll wheel: poll accumulated delta and dispatch once per frame */
    int wheel = mouse_consume_wheel();
    if (wheel != 0) {
        dirty_all();
        gui_handle_wheel(mx, my, wheel);
    }

    gui2_tick();

    /* 重绘条件：有脏标记 / 模态窗口开着 / 光标闪烁相位变了 / 至少每 250 ms 一次（兜底）；
     * 而且距上一帧至少 GUI_FRAME_MS（模态窗口、拖拽窗口也受这个上限约束）。 */
    static uint32_t last_frame_ms = 0, last_phase = 0xFFFFFFFFu;
    uint32_t now = clock_ms();
    uint32_t phase = now / GUI_BLINK_MS;
    int dirty = g_terminal.redraw_needed;
    for (int i = 0; i < MAX_WINDOWS - GUI_EXTRA_FIRST; i++)   /* output of an extra terminal */
        if (win_alive[GUI_EXTRA_FIRST + i] && g_extra_term[i].redraw_needed) dirty = 1;
    if (phase != last_phase) dirty = 1;                       /* 光标亮/灭 */
    if (now - last_frame_ms >= 250u) dirty = 1;
    if ((dirty || modal_on || mx != frame_mx || my != frame_my) && now - last_frame_ms >= GUI_FRAME_MS) {
        gui_draw_frame(mx, my);
        last_frame_ms = now; last_phase = phase; frame_mx = mx; frame_my = my;
    }
}

/* One GUI-loop iteration WITHOUT key dispatch: the modal owner reads the
 * keyboard itself, but the mouse keeps working (modal window drag / max /
 * min, the desktop while the modal is minimized), the tick code keeps
 * running, and the frame (desktop + windows + modal) is repainted. */
void gui_modal_pump(void)
{
    mouse_poll_drain();
    gui_poll_mouse();
    if (uw_zn) { int wh = mouse_consume_wheel(); if (wh != 0) { dirty_all(); gui_uwin_wheel(wh); } }   /* DAY78a */
    gui2_tick();
    static uint32_t last_ms = 0;                 /* 模态（write 编辑器）循环同样限制在 ~60 帧/秒 */
    uint32_t now = clock_ms();
    if (now - last_ms >= GUI_FRAME_MS) {
        gui_draw_frame(mouse_x, mouse_y);
        last_ms = now;
    }
}

static void gui_menu_open_window(int wid);

/* DAY77f: run a user program from the GUI (dock, desktop icon). Same path as a typed command: the shell finds the .sw via
 * PATH, the program draws into its own user window (Day 77d) and the call returns when it exits. Output goes to the
 * main terminal buffer (visible when the Terminal window is open). */
int gui_launch_program(const char *cmd)
{
    /* DAY78a: 已经有用户程序在跑（我们是在它的窗口循环里被调用的）-> 并行再开一个，不冻住它；
     * 桌面空闲时（没有程序）照旧经 shell 运行，窗口循环里会驱动界面。 */
    if (aspace_current() != (aspace_t *)0) {
        if (proc_spawn(cmd) >= 0) return 0;
        /* 没法并行（进程表满等）就退回到嵌套运行 */
    }
    terminal_run_command(&g_terminal, cmd);
    g_terminal.redraw_needed = 1;
    return 0;
}

/* DAY85: Dock / 菜单 / 桌面图标的启动器是“开关式”：这个程序的窗口还没有 -> 启动；最小化着 -> 恢复并置顶；开着但不在最前 -> 置顶；
 * 已经在最前 -> 收起（最小化）。以前每点一次都再启动一个程序，点多了窗口堆满、层级混乱。窗口按标题前缀认（一个程序一个窗口）。 */
static void gui_toggle_program(const char *title, const char *cmd)
{
    int id = -1; unsigned best = 0;
    size_t n = strlen(title);
    for (int i = 0; i < UW_MAX; i++) {
        if (!uw[i].used || strncmp(uw[i].title, title, n) != 0) continue;
        if (id < 0 || uw_zs[i] >= best) { id = i; best = uw_zs[i]; }
    }
    if (id < 0) { gui_launch_program(cmd); return; }
    if (uw[id].min)                    { uw[id].min = 0; uw_raise_focus(id); }
    else if (gui_uwin_focus() == id)   { uw[id].min = 1; gui_focus_topmost(); }
    else                               uw_raise_focus(id);
    g_terminal.redraw_needed = 1;
}

/* ===== gui_handle_key ===== */
void gui_handle_key(unsigned char key)
{
    /* DAY107: Enter runs a command (anything may change); keys to a non-terminal window change its content */
    if (key == '\n' || key == '\r' || (active_window != WIN_TERMINAL && active_window < GUI_EXTRA_FIRST)) dirty_all();
    if (popup_menu) {
        popup_menu=0;
        g_terminal.redraw_needed=1;
    }

    /* Dispatch to focused window. active_window is the single source
     * of truth for keyboard focus (kept in sync with z_order top by
     * gui_window_focus()), so this routing can never point at a
     * window that isn't actually the visible top window. */
    if (key == 0x14) { gui_menu_open_window(WIN_TERMINAL); return; }   /* DAY77f: Ctrl+T = open/focus the Terminal */
    terminal_t *act_t = (active_window >= 0) ? gui_terminal_of(active_window) : (terminal_t *)0;
    if (act_t)
        terminal_handle_key(act_t, key);        /* PRE-3: main OR extra terminal */
    else if (active_window == WIN_INFO)
        gui_window2_key(key);
    else if (active_window == WIN_SETTINGS)
        gui_window2_settings_key(key);

    /* Defensive: guarantee a redraw happens even if a handler above
     * (now or in the future) forgets to set the flag itself. */
    g_terminal.redraw_needed = 1;
}

/* ===== gui_handle_wheel (NEW) =====
 * Routes a scroll-wheel notch count to whichever window is under the
 * cursor. Positive delta = scroll back into history / up; negative =
 * scroll toward the newest content / down (matches PGUP/PGDN mapping
 * already used by terminal_handle_key and window2's list scrolling). */
void gui_handle_wheel(int x, int y, int wheel_delta)
{
    if (wheel_delta == 0) return;
    /* Normalise raw hardware notches into +-1 "lines" worth of scroll
     * per call so fast spins don't overshoot wildly; callers that want
     * to scroll multiple lines per notch can multiply inside their own
     * scroll function. Sign convention: hardware reports negative for
     * "scroll up/away" on most IntelliMouse-compatible devices, which
     * we want to map to *scrolling back into history* (positive lines
     * for terminal_scroll / window2 scroll helpers). */
    int lines = (wheel_delta < 0) ? 3 : -3;

    /* Ignore wheel events over the menu bar / dock — nothing scrolls there */
    if (y < MENUBAR_H || dock_contains(x, y)) return;

    /* Find topmost visible, non-minimized window under the cursor */
    for (int zi = z_order_count - 1; zi >= 0; zi--) {
        int i = z_order[zi];
        if (i < 0 || i >= MAX_WINDOWS) continue;
        if (!(windows[i].flags & WIN_VISIBLE)) continue;
        if (  windows[i].flags & WIN_MINIMIZED) continue;
        gui_window_t *w = &windows[i];
        if (x >= w->x && x < w->x + w->w &&
            y >= w->y && y < w->y + w->h) {
            terminal_t *wt = gui_terminal_of(i);
            if (wt && (w->flags & WIN_HAS_TERM)) {
                terminal_scroll(wt, lines);
            } else if (i == WIN_INFO) {
                gui_window2_scroll(lines < 0 ? 1 : -1);
            } else if (i == WIN_SETTINGS) {
                gui_window2_settings_scroll(lines < 0 ? 1 : -1);
            }
            g_terminal.redraw_needed = 1;
            return;
        }
    }
}

/* ===== gui_menu_open_window =====
 * Shared "open, un-minimize, or just focus" helper for every fixed UI
 * element that targets a window id (dock icon, desktop icon, menu item). */
static void gui_menu_open_window(int wid)
{
    if (wid < 0 || wid >= MAX_WINDOWS) return;
    if (!(windows[wid].flags & WIN_VISIBLE)) {
        windows[wid].flags |= WIN_VISIBLE;
        windows[wid].flags &= (unsigned char)~WIN_MINIMIZED;
        gui_window_focus(wid);
    } else if (windows[wid].flags & WIN_MINIMIZED) {
        windows[wid].flags &= (unsigned char)~WIN_MINIMIZED;
        gui_window_focus(wid);
    } else {
        gui_window_focus(wid);
    }
    g_terminal.redraw_needed = 1;
}

/* ===== window operations shared by the title-bar buttons and the App menu ===== */
static void gui_close_window(int i)
{
    if (i < 0 || i >= MAX_WINDOWS) return;
    if (i >= GUI_EXTRA_FIRST) { gui_window_destroy(i); return; }   /* PRE-3: dynamic window */
    windows[i].flags &= (unsigned char)~WIN_VISIBLE;
    if (resize_win == i) resize_win = -1;
    if (drag_win   == i) drag_win   = -1;
    if (active_window == i) gui_focus_topmost();
    g_terminal.redraw_needed = 1;
}

static void gui_minimize_window(int i)
{
    if (i < 0 || i >= MAX_WINDOWS) return;
    windows[i].flags |= WIN_MINIMIZED;
    if (resize_win == i) resize_win = -1;
    if (drag_win   == i) drag_win   = -1;
    if (active_window == i) gui_focus_topmost();
    g_terminal.redraw_needed = 1;
}

static void gui_toggle_maximize(int i)
{
    if (i < 0 || i >= MAX_WINDOWS) return;
    gui_window_t *w = &windows[i];
    if (!win_maximized[i]) {
        win_saved_x[i]=w->x; win_saved_y[i]=w->y;
        win_saved_w[i]=w->w; win_saved_h[i]=w->h;
        w->x = DESK_X; w->y = DESK_Y;
        w->w = DESK_W; w->h = DESK_H;
        win_maximized[i] = 1;
    } else {
        w->x=win_saved_x[i]; w->y=win_saved_y[i];
        w->w=win_saved_w[i]; w->h=win_saved_h[i];
        win_maximized[i]=0;
    }
    if (resize_win == i) resize_win = -1;      /* the two interactions never race */
    gui_window_focus(i);
    g_terminal.redraw_needed = 1;
}

/* New Terminal: top-bar button, App/Programs menu, dock "+" icon, desktop icon.
 * Reports a full window table in the main terminal. */
static void gui_do_new_terminal(void)
{
    if (gui_window_new_terminal() < 0) {
        terminal_t *t = gui_terminal_of(WIN_TERMINAL);
        if (t) terminal_puts(t, "term: window limit reached\n", TERM_COL_ERROR);
    }
    g_terminal.redraw_needed = 1;
}

static void gui_menu_action(int act)
{
    switch (act) {
    case A_ABOUT:     gui_toggle_program("About LumaOS", "info"); break;
    case A_SETUP:     gui_toggle_program("LumaOS Setup", "setup"); break;
    case A_SETTINGS:  gui_menu_open_window(WIN_SETTINGS); break;
    case A_SHUTDOWN:  sys_shutdown(); break;
    case A_REBOOT:    sys_reboot();   break;
    case A_NEWTERM:   gui_do_new_terminal(); break;
    case A_CLOSEWIN:  if (active_window >= 0) gui_close_window(active_window);    break;
    case A_MINWIN:    if (active_window >= 0) gui_minimize_window(active_window); break;
    case A_ZOOMWIN:   if (active_window >= 0) gui_toggle_maximize(active_window); break;
    case A_HELP:      gui_toggle_program("Help", "help");    break;
    case A_VERSION:   gui_toggle_program("Version", "version"); break;
    default: break;
    }
}

/* ===== gui_handle_mouse ===== */
void gui_handle_mouse(int x, int y, int left, int right)
{
    (void)right;
    int click = (left && !click_prev_left);

    /* ---- DAY43 PRE-4: the modal window (write editor) gets first pick ---- */
    if (modal_mouse(x, y, left, click)) return;
    if (uw_mouse(x, y, left, click)) return;                 /* DAY78a: 用户窗口 */

    /* hover feedback: repaint when the dock hover target changes, or while a
     * menu is open (its rows highlight under the cursor) */
    {
        static int last_hover = -2;
        int hd = dock_hover_item(x, y);
        if (hd != last_hover) { last_hover = hd; g_terminal.redraw_needed = 1; }
        if (popup_menu) g_terminal.redraw_needed = 1;
        if (y < MENUBAR_H) g_terminal.redraw_needed = 1;   /* menu title hover */
    }

    /* ---- Active resize: highest priority while in progress (④ NEW) ---- */
    if (resize_win >= 0) {
        if (left) {
            gui_window_t *w = &windows[resize_win];
            int nw = x - resize_off_x - w->x;
            int nh = y - resize_off_y - w->y;
            if (nw < MIN_WIN_W) nw = MIN_WIN_W;
            if (nh < MIN_WIN_H) nh = MIN_WIN_H;
            if (w->x + nw > SCREEN_W) nw = SCREEN_W - w->x;
            if (w->y + nh > SCREEN_H) nh = SCREEN_H - w->y;
            w->w = nw; w->h = nh;
            g_terminal.redraw_needed = 1;
            return;
        } else {
            resize_win = -1;
        }
    }

    /* ---- Active drag: move window ---- */
    if (drag_win >= 0) {
        if (left) {
            int nx = x - drag_off_x;
            int ny = y - drag_off_y;
            if (nx + windows[drag_win].w > DESK_X + DESK_W) nx = DESK_X + DESK_W - windows[drag_win].w;
            if (ny + windows[drag_win].h > DESK_Y + DESK_H) ny = DESK_Y + DESK_H - windows[drag_win].h;
            if (nx < DESK_X) nx = DESK_X;
            if (ny < DESK_Y) ny = DESK_Y;
            windows[drag_win].x = nx;
            windows[drag_win].y = ny;
            g_terminal.redraw_needed = 1;
            return;
        } else {
            drag_win = -1;
        }
    }

    /* ---- MenuBar ---- */
    if (y < MENUBAR_H) {
        menubar_app_name();
        if (!click) {
            /* macOS behaviour: with a menu open, hovering another title switches to it */
            if (popup_menu >= MENU_LOGO && popup_menu <= MENU_HELP) {
                int m = menubar_menu_at(x);
                if (m && m != popup_menu) popup_menu = m;
            }
            return;
        }
        {
            int m = menubar_menu_at(x);
            popup_menu = (m && m != popup_menu) ? m : 0;
        }
        g_terminal.redraw_needed = 1;
        return;
    }

    /* ---- Open popup menu: pick an item, or close on any other click ---- */
    if (popup_menu && click) {
        int item = popup_item_at(popup_menu, x, y);
        int m = popup_menu;
        popup_menu = 0;
        g_terminal.redraw_needed = 1;
        if (item >= 0) {
            int n; const mitem_t *it = menu_items(m, &n);
            gui_menu_action(it[item].act);
        }
        return;
    }

    /* ---- Dock ---- */
    if (dock_contains(x, y)) {
        if (!click) return;
        popup_menu = 0;
        int hi = dock_hover_item(x, y);
        if (hi >= 0) {
            int wid = dock_items[hi].win_id;
            if (wid == DOCK_ACT_FILES) { gui_toggle_program("Explorer", "explorer"); }
            else if (wid == DOCK_ACT_INFO) { gui_toggle_program("About LumaOS", "info"); }
            else if (wid == DOCK_ACT_TEXT) { gui_toggle_program("Textpad", "textpad untitled.txt"); }
            else if (wid >= 0) {
                if (!(windows[wid].flags & WIN_VISIBLE)) {
                    windows[wid].flags |= WIN_VISIBLE;
                    windows[wid].flags &= (unsigned char)~WIN_MINIMIZED;
                    gui_window_focus(wid);
                } else if (windows[wid].flags & WIN_MINIMIZED) {
                    windows[wid].flags &= (unsigned char)~WIN_MINIMIZED;
                    gui_window_focus(wid);
                } else if (wid == active_window) {
                    windows[wid].flags |= WIN_MINIMIZED;
                    gui_focus_topmost();
                } else {
                    gui_window_focus(wid);
                }
            }
            g_terminal.redraw_needed = 1;
        }
        return;
    }

    /* ---- Window button / resize-grip hit-test (walk z_order top→bottom) ---- */
    if (click) {
        for (int zi = z_order_count-1; zi >= 0; zi--) {
            int i = z_order[zi];
            if (i < 0 || i >= MAX_WINDOWS) continue;
            if (!(windows[i].flags & WIN_VISIBLE)) continue;
            if (  windows[i].flags & WIN_MINIMIZED) continue;
            gui_window_t *w = &windows[i];

            /* Must be within the window's own rect at all to claim this click */
            if (x < w->x || x >= w->x+w->w || y < w->y || y >= w->y+w->h)
                continue;

            /* Resize grip (bottom-right corner), only if not maximized */
            if (!win_maximized[i]) {
                int gx = w->x + w->w - RESIZE_HANDLE_SZ;
                int gy = w->y + w->h - RESIZE_HANDLE_SZ;
                if (x >= gx && x < w->x+w->w && y >= gy && y < w->y+w->h) {
                    gui_window_focus(i);
                    resize_win   = i;
                    resize_off_x = x - (w->x + w->w);
                    resize_off_y = y - (w->y + w->h);
                    return;
                }
            }

            /* Button row: gated on x falling inside the three buttons
             * themselves, otherwise it would swallow title-bar drags. */
            int bx_right = w->x + w->w - 2;
            int mnbx = bx_right - WIN_BTN_W - 1 - WIN_BTN_W - 1 - WIN_BTN_W;
            if (y >= w->y+(TITLEBAR_H - WIN_BTN_H) / 2 && y < w->y+(TITLEBAR_H - WIN_BTN_H) / 2+WIN_BTN_H &&
                x >= mnbx  && x < bx_right) {
                int b = chrome_button_at(x, y, w->x, w->y, w->w);
                if (b == 1) { gui_close_window(i);    return; }
                if (b == 2) { gui_toggle_maximize(i); return; }
                if (b == 3) { gui_minimize_window(i); return; }
                /* a 1px gap between buttons: still claim focus/raise */
                gui_window_focus(i);
                return;
            }

            /* Titlebar: focus + start drag. (PRE-3 ①: tested BEFORE the
             * Settings controls so Settings can be dragged too.) */
            if (y < w->y+TITLEBAR_H) {
                gui_window_focus(i);
                if (win_maximized[i]) {
                    /* dragging a maximized window restores it first,
                     * centred under the cursor (Windows behaviour) */
                    int rw = win_saved_w[i], rh = win_saved_h[i];
                    int rx = x - rw / 2;
                    if (rx + rw > DESK_X + DESK_W) rx = DESK_X + DESK_W - rw;
                    if (rx < DESK_X) rx = DESK_X;
                    w->x = rx; w->y = y - TITLEBAR_H / 2;
                    if (w->y < MENUBAR_H) w->y = MENUBAR_H;
                    w->w = rw; w->h = rh;
                    win_maximized[i] = 0;
                }
                drag_win   = i;
                drag_off_x = x - w->x;
                drag_off_y = y - w->y;
                return;
            }

            /* Settings panel: let window2 try to handle interactive rows */
            if (i == WIN_SETTINGS) {
                gui_window_focus(i);
                if (gui_window2_settings_click(x, y)) {
                    g_terminal.redraw_needed = 1;
                    return;
                }
                return;
            }

            /* Body click: just focus/raise */
            gui_window_focus(i);
            return;
        }

        /* The click missed every window: bare desktop -> desktop icons. */
        if (g_show_desktop_icons) {
            for (int di = 0; di < desk_icon_count; di++) {
                desk_icon_t *ic = &desk_icons[di];
                if (!ic->visible) continue;
                if (x >= ic->x - 8 && x < ic->x + DESK_ICON_SZ + 8 &&
                    y >= ic->y && y < ic->y + DESK_ICON_SZ + 18) {
                    if (ic->win_id == DOCK_ACT_FILES) { gui_toggle_program("Explorer", "explorer"); return; }
                    if (ic->win_id == DOCK_ACT_INFO)  { gui_toggle_program("About LumaOS", "info"); return; }
                    if (ic->win_id < 0) return;
                    gui_menu_open_window(ic->win_id);
                    return;
                }
            }
        }
    }
}

void gui_update_mouse(int mx, int my) { (void)mx; (void)my; }
