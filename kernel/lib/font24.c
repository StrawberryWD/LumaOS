/* kernel/lib/font24.c - DAY93: load asc24.bin / hzk24.bin into the font arena. See font24.h. */
#include "font24.h"
#include "string.h"
#include "../core/kernel.h"
#include "../fs/iso9660/iso9660.h"
#include "../fs/lmfs/lmfs.h"
#include "../core/clock.h"

static int  g_ready;
static char g_src[48] = "(not loaded)";
static unsigned g_sum;

/* Charsets: each = Unicode map (tools/mkcharmap.py) + the CJK font file(s). DAY97: BOTH fonts stay resident in the arena
 * (asc24 | hzk24 | hzk24t); the active charset is searched first and the other one is the fallback, so a character that the
 * active charset lacks (e.g. 體 under zh-CN, 国 under zh-TW) is still drawn from the other font; only if neither has it is a box drawn. */
#include "charmap.h"
typedef struct { const char *id; const charmap_t *map; const char *cd_name, *hd_name; uint32_t glyphs, off; int loaded; } charset_t;
static charset_t g_sets[] = {
    { "zh-CN", &charmap_gb2312, "FONTS/HZK24.BIN",  "System/Fonts/hzk24.bin",  94 * 94, ASC24_BYTES, 0 },
    { "zh-TW", &charmap_big5,   "FONTS/HZK24T.BIN", "System/Fonts/hzk24t.bin", 13706,   ASC24_BYTES + 94 * 94 * 72, 0 },
};
#define N_SETS ((int)(sizeof g_sets / sizeof g_sets[0]))
static int g_set;                                        /* active charset index */
static int g_medium;                                     /* 0 none, 1 CD0, 2 HD0 */
static lmfs_fs_t *g_lf;

static uint8_t *asc_base(void) { return (uint8_t *)(uintptr_t)FONT24_ARENA; }
static uint8_t *hzk_of(const charset_t *cs) { return (uint8_t *)(uintptr_t)(FONT24_ARENA + cs->off); }

static int nonblank(const uint8_t *p, unsigned n) { for (unsigned i = 0; i < n; i++) if (p[i]) return 1; return 0; }

/* read a whole LMFS file of exactly `want` bytes into buf */
static int read_exact(lmfs_fs_t *fs, const char *path, void *buf, uint32_t want)
{
    uint32_t ino; lmfs_inode_t n;
    if (lmfs_resolve_path(fs, LMFS_ROOT_INODE_NUM, path, &ino) != 0) return -1;
    if (lmfs_read_inode(fs, ino, &n) != 0 || n.type != LMFS_TYPE_FILE || n.file_size != want) return -1;
    return lmfs_read(fs, ino, buf, want, 0) == (int)want ? (int)want : -1;
}

/* the loaded data must really look like the fonts: 'A' has pixels, the space is blank, and 中 (U+4E2D, in both charsets) has pixels */
static int validate(const charset_t *cs)
{
    if (!asc_base()['A'] || !asc_base()[' '] || !nonblank(asc_base() + 256 + 'A' * 72, 72) || nonblank(asc_base() + 256 + ' ' * 72, 72)) return -1;
    int gi = charmap_lookup(cs->map, 0x4E2D);
    if (gi < 0 || (uint32_t)gi >= cs->glyphs || !nonblank(hzk_of(cs) + (uint32_t)gi * 72, 72)) return -1;
    return 0;
}

static void update_checksum(void)                        /* FNV-1a over asc24 + the ACTIVE hzk (same value as before DAY97) */
{
    unsigned h = 2166136261u;
    const uint8_t *a = asc_base();
    for (unsigned i = 0; i < ASC24_BYTES; i++) h = (h ^ a[i]) * 16777619u;
    const uint8_t *z = hzk_of(&g_sets[g_set]);
    for (unsigned i = 0; i < g_sets[g_set].glyphs * 72u; i++) h = (h ^ z[i]) * 16777619u;
    g_sum = h;
}

static void update_src(void)
{
    const char *base = g_medium == 1 ? "CD0/FONTS" : "HD0/System/Fonts";
    size_t n = strlen(base); memcpy(g_src, base, n);
    memcpy(g_src + n, g_set ? " (zh-TW)" : " (zh-CN)", 9);
}

/* the CJK font of charset `cs` from the current medium */
static int load_hzk(charset_t *cs)
{
    uint32_t total = cs->glyphs * 72u; uint8_t *dst = hzk_of(cs);
    cs->loaded = 0;
    if (g_medium == 1) {
        iso_entry_t e;
        if (iso9660_lookup(cs->cd_name, &e) != 0 || e.size != total) return -2;
        for (uint32_t pos = 0; pos < total; ) {
            uint32_t n = total - pos < 65536u ? total - pos : 65536u;
            if (iso9660_read(&e, pos, dst + pos, n) != (int)n) return -3;
            pos += n;
        }
    } else {            /* HD0: LMFS 1.0 files max 264 KB, the installer splits a font into name.0 .. name.N of HZK24_PART_BYTES (the last one shorter) */
        char nm[48]; size_t l = strlen(cs->hd_name);
        memcpy(nm, cs->hd_name, l);
        nm[l] = '.'; nm[l + 2] = 0;
        for (uint32_t part = 0, pos = 0; pos < total; part++, pos += HZK24_PART_BYTES) {
            uint32_t n = total - pos < HZK24_PART_BYTES ? total - pos : HZK24_PART_BYTES;
            nm[l + 1] = (char)('0' + part);
            if (read_exact(g_lf, nm, dst + pos, n) != (int)n) return -2 - (int)part;
        }
    }
    int r = validate(cs);
    if (r == 0) cs->loaded = 1;
    return r;
}

static int load_all(void)           /* zh-CN is required; zh-TW is optional (an older install without hzk24t still boots) */
{
    g_ready = 0; g_set = 0;
    int r = load_hzk(&g_sets[0]);
    if (r < 0) return r;
    for (int i = 1; i < N_SETS; i++) load_hzk(&g_sets[i]);
    update_checksum(); update_src(); g_ready = 1;
    font24_cache_flush();
    return 0;
}

int font24_load_cd(void)
{
    g_medium = 1; g_ready = 0;
    if (iso9660_read_file("FONTS/ASC24.BIN", asc_base(), ASC24_BYTES) != (int)ASC24_BYTES) return -1;
    return load_all();
}

int font24_load_hd(lmfs_fs_t *lf)
{
    g_medium = 2; g_lf = lf; g_ready = 0;
    if (read_exact(lf, "System/Fonts/asc24.bin", asc_base(), ASC24_BYTES) != (int)ASC24_BYTES) return -1;
    return load_all();
}

/* DAY97: switch the priority charset ("zh-CN" Simplified / "zh-TW" Traditional). Both fonts are resident, so this is instant. 0 = ok */
int font24_select(const char *id)
{
    if (!g_ready) return -1;
    for (int i = 0; i < N_SETS; i++) if (!strcmp(g_sets[i].id, id)) {
        if (!g_sets[i].loaded) return -2;
        g_set = i; update_checksum(); update_src();
        return 0;
    }
    return -2;
}
const char *font24_charset(void) { return g_sets[g_set].id; }

int         font24_ready(void)    { return g_ready; }
unsigned    font24_checksum(void) { return g_sum; }
const char *font24_source(void)   { return g_src; }

/* ---- DAY94/95/97: glyph lookup ----------------------------------------------------------------------------------- */
int font_get_glyph(uint32_t cp, glyph24_t *g)
{
    if (!g_ready) return -1;
    if (cp >= 32 && cp <= 126) {
        g->w = asc_base()[cp]; g->h = 24; g->bytes_per_row = 3; g->bits = asc_base() + 256 + cp * 72u;
        return 0;
    }
    for (int k = 0; k < N_SETS; k++) {                   /* the active charset first, then the others (each lookup = 2 array reads, no loop over glyphs) */
        const charset_t *cs = &g_sets[(g_set + k) % N_SETS];
        if (!cs->loaded) continue;
        int gi = charmap_lookup(cs->map, cp);
        if (gi < 0) continue;
        g->w = 24; g->h = 24; g->bytes_per_row = 3; g->bits = hzk_of(cs) + (uint32_t)gi * 72u;
        return 0;
    }
    return -1;
}

uint32_t font_utf8_next(const char **sp)
{
    const uint8_t *s = (const uint8_t *)*sp;
    if (!s[0]) return 0;
    uint32_t c = s[0]; int n = 0;
    if (c < 0x80) { *sp += 1; return c; }
    else if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; n = 3; }
    else { *sp += 1; return 0xFFFD; }
    for (int i = 1; i <= n; i++) {
        if ((s[i] & 0xC0) != 0x80) { *sp += i; return 0xFFFD; }   /* truncated sequence: consume what was there */
        c = (c << 6) | (s[i] & 0x3F);
    }
    *sp += n + 1;
    return c;
}

/* ---- DAY95: draw glyphs / UTF-8 text on the screen ---------------------------------------------------------------- */
typedef font24_px_fn px_fn;

/* draw one glyph with its top-left corner at (x,y); missing glyphs get a hollow box (so a gap is visible, never silent) */
int font24_draw_glyph_with(px_fn px, int x, int y, uint32_t cp, unsigned char color)
{
    glyph24_t g;
    if (font_get_glyph(cp, &g) != 0) {
        int w = cp < 0x2E80 ? 12 : 24;
        for (int i = 2; i < w - 2; i++) { px(x + i, y + 3, color); px(x + i, y + 20, color); }
        for (int j = 3; j <= 20; j++)   { px(x + 2, y + j, color); px(x + w - 3, y + j, color); }
        return w;
    }
    for (int row = 0; row < g.h; row++) {
        const uint8_t *r = g.bits + row * g.bytes_per_row;
        for (int col = 0; col < g.w; col++)
            if (r[col >> 3] & (0x80 >> (col & 7))) px(x + col, y + row, color);
    }
    return g.w;
}

int font24_draw_text_with(px_fn px, int x, int y, const char *utf8, unsigned char color)   /* returns the advance in pixels */
{
    int x0 = x;
    for (uint32_t cp; (cp = font_utf8_next(&utf8)) != 0; ) {
        if (cp == '\n') { x = x0; y += 26; continue; }
        x += font24_draw_glyph_with(px, x, y, cp, color);
    }
    return x - x0;
}

int font24_text_width(const char *utf8)
{
    int w = 0;
    for (uint32_t cp; (cp = font_utf8_next(&utf8)) != 0; ) { glyph24_t g; w += (font_get_glyph(cp, &g) == 0) ? g.w : (cp < 0x2E80 ? 12 : 24); }
    return w;
}

/* ---- DAY97: scaled text for the GUI chrome (title bars, menus: 14 px high instead of 24) ---------------------------------
 * Each output pixel covers a (24/H x w/ow) block of the 24-dot glyph; it is inked when >= 40 % of that block is. Integer math only. */
static int sc_w(int w, int H) { int r = (w * H + 12) / 24; return r < 1 ? 1 : r; }

/* DAY98: glyph cache. The scaled bitmap of a glyph never changes, but computing it costs H*ow*(~2x2..3x3) reads per glyph, and the GUI redraws
 * the same few labels every frame. Direct-mapped table of 512 entries keyed by (address of the 24-dot source bitmap, H): the source address
 * identifies the glyph AND the charset it was resolved from, so a zh-CN <-> zh-TW switch needs no flush (a changed priority simply resolves
 * to other addresses). One probe = one multiply, a shift and two compares; a collision just recomputes (no chains, no allocation). */
#define GC_N 512
typedef struct { const uint8_t *key; uint8_t H, ow; uint8_t bits[24 * 3]; } gc_t;      /* bits: H rows x 3 bytes, MSB = leftmost (ow <= 24) */
static gc_t g_gc[GC_N];
static unsigned g_gc_hit, g_gc_miss;

void font24_cache_flush(void) { for (int i = 0; i < GC_N; i++) g_gc[i].key = 0; }
void font24_cache_stats(unsigned *hits, unsigned *misses) { *hits = g_gc_hit; *misses = g_gc_miss; }
static unsigned gc_slot(const uint8_t *src, int H)
{
    unsigned off = (unsigned)((uintptr_t)src - FONT24_ARENA) >> 3;                  /* glyph start addresses are 8-byte aligned */
    return ((off * 2654435761u) >> 23 ^ (unsigned)H * 37u) & (GC_N - 1);
}

static void scale_into(gc_t *e, const glyph24_t *g, int H, int ow)
{
    for (int i = 0; i < H * 3; i++) e->bits[i] = 0;
    for (int oy = 0; oy < H; oy++) {
        int sy0 = oy * 24 / H, sy1 = ((oy + 1) * 24 + H - 1) / H; if (sy1 > 24) sy1 = 24;
        for (int ox = 0; ox < ow; ox++) {
            int sx0 = ox * g->w / ow, sx1 = ((ox + 1) * g->w + ow - 1) / ow; if (sx1 > g->w) sx1 = g->w;
            int ink = 0, tot = 0;
            for (int sy = sy0; sy < sy1; sy++) {
                const uint8_t *r = g->bits + sy * g->bytes_per_row;
                for (int sx = sx0; sx < sx1; sx++) { tot++; if (r[sx >> 3] & (0x80 >> (sx & 7))) ink++; }
            }
            if (tot && ink * 100 >= 40 * tot) e->bits[oy * 3 + (ox >> 3)] |= (uint8_t)(0x80 >> (ox & 7));
        }
    }
}

static int draw_glyph_scaled(px_fn px, int x, int y, uint32_t cp, unsigned char color, int H)
{
    glyph24_t g;
    if (font_get_glyph(cp, &g) != 0) {
        int ow = sc_w(cp < 0x2E80 ? 12 : 24, H), y0 = H * 3 / 24, y1 = H * 20 / 24;
        for (int i = 1; i < ow - 1; i++) { px(x + i, y + y0, color); px(x + i, y + y1, color); }
        for (int j = y0; j <= y1; j++)   { px(x + 1, y + j, color); px(x + ow - 2, y + j, color); }
        return ow;
    }
    int ow = sc_w(g.w, H);
    gc_t *e = &g_gc[gc_slot(g.bits, H)];
    if (e->key == g.bits && e->H == H) g_gc_hit++;
    else { g_gc_miss++; scale_into(e, &g, H, ow); e->key = g.bits; e->H = (uint8_t)H; e->ow = (uint8_t)ow; }
    for (int oy = 0; oy < H; oy++)
        for (int ox = 0; ox < ow; ox++)
            if (e->bits[oy * 3 + (ox >> 3)] & (0x80 >> (ox & 7))) px(x + ox, y + oy, color);
    return ow;
}

int font24_draw_text_scaled_with(px_fn px, int x, int y, const char *utf8, unsigned char color, int H)
{
    int x0 = x;
    for (uint32_t cp; (cp = font_utf8_next(&utf8)) != 0; ) x += draw_glyph_scaled(px, x, y, cp, color, H);
    return x - x0;
}

int font24_text_width_scaled(const char *utf8, int H)
{
    int w = 0;
    for (uint32_t cp; (cp = font_utf8_next(&utf8)) != 0; ) { glyph24_t g; w += sc_w(font_get_glyph(cp, &g) == 0 ? g.w : (cp < 0x2E80 ? 12 : 24), H); }
    return w;
}

extern void vga_put_pixel(int x, int y, unsigned char color);
int vga_draw_text24(int x, int y, const char *utf8, unsigned char color) { return font24_draw_text_with(vga_put_pixel, x, y, utf8, color); }
int vga_draw_text_scaled(int x, int y, const char *utf8, unsigned char color, int H) { return font24_draw_text_scaled_with(vga_put_pixel, x, y, utf8, color, H); }

/* DAY98: `font -b` benchmark: draw the same label set `iters` times with the cache flushed before every round (cold = every glyph recomputed,
 * what DAY97 did every frame) and with a warm cache. Pixels go to a counting sink, so only the glyph work is measured. */
static unsigned g_sink;
static void sink_px(int x, int y, unsigned char c) { g_sink += (unsigned)(x + y + c); }
void font24_bench(int iters, unsigned *cold_ms, unsigned *warm_ms)
{
    static const char *lab[] = { "终端 设置 资源管理器 Hello", "關於 LumaOS 系統設定 檔案總管", "新建终端 最小化 缩放 关闭窗口" };
    unsigned t0 = clock_ms();
    for (int i = 0; i < iters; i++) { font24_cache_flush(); for (int k = 0; k < 3; k++) font24_draw_text_scaled_with(sink_px, 0, 0, lab[k], 1, 14); }
    unsigned t1 = clock_ms();
    for (int i = 0; i < iters; i++) for (int k = 0; k < 3; k++) font24_draw_text_scaled_with(sink_px, 0, 0, lab[k], 1, 14);
    unsigned t2 = clock_ms();
    *cold_ms = t1 - t0; *warm_ms = t2 - t1;
}
