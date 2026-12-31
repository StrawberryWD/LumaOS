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
typedef struct { const char *id; const charmap_t *map; const char *cd_name, *hd_name; uint32_t glyphs, off, loaded;
                 const char *cd14, *hd14; uint32_t off14, loaded14; } charset_t;
static charset_t g_sets[] = {
    { "zh-CN", &charmap_gb2312, "FONTS/HZK24.BIN",  "System/Fonts/hzk24.bin",  94 * 94, ASC24_BYTES, 0,
      "FONTS/HZK14.BIN",  "System/Fonts/hzk14.bin",  ASC24_BYTES + 94 * 94 * 72 + 13706 * 72 + ASC14_BYTES, 0 },
    { "zh-TW", &charmap_big5,   "FONTS/HZK24T.BIN", "System/Fonts/hzk24t.bin", 13706,   ASC24_BYTES + 94 * 94 * 72, 0,
      "FONTS/HZK14T.BIN", "System/Fonts/hzk14t.bin", ASC24_BYTES + 94 * 94 * 72 + 13706 * 72 + ASC14_BYTES + 94 * 94 * 32, 0 },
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

/* one font file from the current medium into dst. CD0: the whole file (64 KB chunks). HD0: LMFS 1.0 files max 264 KB, so the installer split it into
 * name.0 .. name.N of `part` bytes (the last one shorter). 0 = ok */
static int load_blob(const char *cd_name, const char *hd_name, uint32_t total, uint32_t part, uint8_t *dst)
{
    if (g_medium == 1) {
        iso_entry_t e;
        if (iso9660_lookup(cd_name, &e) != 0 || e.size != total) return -2;
        for (uint32_t pos = 0; pos < total; ) {
            uint32_t n = total - pos < 65536u ? total - pos : 65536u;
            if (iso9660_read(&e, pos, dst + pos, n) != (int)n) return -3;
            pos += n;
        }
    } else {
        char nm[48]; size_t l = strlen(hd_name);
        memcpy(nm, hd_name, l);
        nm[l] = '.'; nm[l + 2] = 0;
        for (uint32_t k = 0, pos = 0; pos < total; k++, pos += part) {
            uint32_t n = total - pos < part ? total - pos : part;
            nm[l + 1] = (char)('0' + k);
            if (read_exact(g_lf, nm, dst + pos, n) != (int)n) return -2 - (int)k;
        }
    }
    return 0;
}

/* the 24-dot CJK font of charset `cs` */
static int load_hzk(charset_t *cs)
{
    cs->loaded = 0;
    int r = load_blob(cs->cd_name, cs->hd_name, cs->glyphs * 72u, HZK24_PART_BYTES, hzk_of(cs));
    if (r < 0) return r;
    r = validate(cs);
    if (r == 0) cs->loaded = 1;
    return r;
}

/* DAY99: the crisp 14 px UI font (16x16 cells): asc14 + one hz14 per charset. Optional: without it the GUI falls back to the scaled 24-dot font. */
#define HZ14_PART 131072u
static int g_asc14_ok;
static uint8_t *asc14_base(void) { return (uint8_t *)(uintptr_t)(FONT24_ARENA + ASC24_BYTES + 94 * 94 * 72 + 13706 * 72); }
static uint8_t *hz14_of(const charset_t *cs) { return (uint8_t *)(uintptr_t)(FONT24_ARENA + cs->off14); }
static void load_ui14(void)
{
    g_asc14_ok = 0;
    for (int i = 0; i < N_SETS; i++) g_sets[i].loaded14 = 0;
    if (g_medium == 1) { if (iso9660_read_file("FONTS/ASC14.BIN", asc14_base(), ASC14_BYTES) != (int)ASC14_BYTES) return; }
    else if (read_exact(g_lf, "System/Fonts/asc14.bin", asc14_base(), ASC14_BYTES) != (int)ASC14_BYTES) return;
    if (!asc14_base()['A' ] || !nonblank(asc14_base() + 256 + 'A' * 32, 32)) return;
    g_asc14_ok = 1;
    for (int i = 0; i < N_SETS; i++) {
        charset_t *cs = &g_sets[i];
        if (load_blob(cs->cd14, cs->hd14, cs->glyphs * 32u, HZ14_PART, hz14_of(cs)) != 0) continue;
        int gi = charmap_lookup(cs->map, 0x4E2D);
        if (gi >= 0 && nonblank(hz14_of(cs) + (uint32_t)gi * 32, 32)) cs->loaded14 = 1;
    }
}

static int load_all(void)           /* zh-CN is required; zh-TW is optional (an older install without hzk24t still boots) */
{
    g_ready = 0; g_set = 0;
    int r = load_hzk(&g_sets[0]);
    if (r < 0) return r;
    for (int i = 1; i < N_SETS; i++) load_hzk(&g_sets[i]);
    load_ui14();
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

/* ---- DAY99: the 14 px UI font (title bars, menus, tooltips) ------------------------------------------------------ */
#define UI14_ADV 15            /* CJK advance: 14 px glyph + 1 px gap */
int font14_ready(void) { return g_ready && g_asc14_ok; }

typedef struct { int w; const uint8_t *bits; } g14_t;          /* 16 rows x 2 bytes, MSB = leftmost */
static int get14(uint32_t cp, g14_t *g)
{
    if (cp >= 32 && cp <= 126) { g->w = asc14_base()[cp]; g->bits = asc14_base() + 256 + cp * 32u; return 0; }
    for (int k = 0; k < N_SETS; k++) {                      /* active charset first, then the other, as for the 24-dot font */
        const charset_t *cs = &g_sets[(g_set + k) % N_SETS];
        if (!cs->loaded14) continue;
        int gi = charmap_lookup(cs->map, cp);
        if (gi < 0) continue;
        g->w = UI14_ADV; g->bits = hz14_of(cs) + (uint32_t)gi * 32u; return 0;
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
    /* DAY104: overlong forms (C0 80 would end the string early), surrogates and > U+10FFFF are invalid */
    if (c < (n == 1 ? 0x80u : n == 2 ? 0x800u : 0x10000u) || (c >= 0xD800u && c <= 0xDFFFu) || c > 0x10FFFFu) return 0xFFFD;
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

/* DAY111: glyph render cache for the 14 px font: (code point, charset) -> width + 16 ready-to-blit rows. Direct mapped. */
#define RC_N 512
typedef struct { uint32_t key; uint8_t set, w; uint16_t rows[16]; } rc_t;
static rc_t g_rc[RC_N];
static const rc_t *render14(uint32_t cp)
{
    rc_t *e = &g_rc[(cp ^ (cp >> 9)) & (RC_N - 1)];
    if (e->key == cp + 1 && e->set == (uint8_t)g_set) return e;
    g14_t g;
    if (get14(cp, &g) != 0) return 0;                       /* missing glyphs are not cached: the caller draws the box */
    for (int r = 0; r < 16; r++) e->rows[r] = (uint16_t)(((unsigned)g.bits[r * 2] << 8) | g.bits[r * 2 + 1]);
    e->w = (uint8_t)g.w; e->set = (uint8_t)g_set; e->key = cp + 1;
    return e;
}
extern void vga_put_pixel(int x, int y, unsigned char color);
extern void vga_blit_mono(int x, int y, const uint16_t *rows, int h, unsigned char color);

int font14_draw_text_with(px_fn px, int x, int y, const char *utf8, unsigned char color)
{
    int x0 = x;
    for (uint32_t cp; (cp = font_utf8_next(&utf8)) != 0; ) {
        g14_t g;
        if (get14(cp, &g) != 0) {                                   /* missing: hollow box */
            int w = cp < 0x2E80 ? 8 : UI14_ADV;
            for (int i = 1; i < w - 2; i++) { px(x + i, y + 2, color); px(x + i, y + 13, color); }
            for (int j = 2; j <= 13; j++)   { px(x + 1, y + j, color); px(x + w - 3, y + j, color); }
            x += w; continue;
        }
        const rc_t *e = px == vga_put_pixel ? render14(cp) : 0;              /* DAY111: screen = fast path */
        if (e) vga_blit_mono(x, y, e->rows, 16, color);
        else for (int row = 0; row < 16; row++) {
            unsigned v = ((unsigned)g.bits[row * 2] << 8) | g.bits[row * 2 + 1];
            if (!v) continue;
            for (int col = 0; col < 16; col++) if (v & (0x8000u >> col)) px(x + col, y + row, color);
        }
        x += g.w;
    }
    return x - x0;
}

/* DAY99: one terminal cell character. ASCII = 8x16 monospace (asc8x16.h), anything else = the 14 px CJK glyph (16 px wide = 2 cells), hollow box
 * when neither charset has it. Returns the number of 8 px cells used (1 or 2). */
#include "asc8x16.h"
int font14_cell_char(px_fn px, int x, int y, uint32_t cp, unsigned char color)
{
    if (cp >= 32 && cp <= 126 && px == vga_put_pixel) {                        /* DAY111 */
        uint16_t rows[16];
        for (int r = 0; r < 16; r++) rows[r] = (uint16_t)((unsigned)asc8x16[cp - 32][r] << 8);
        vga_blit_mono(x, y, rows, 16, color);
        return 1;
    }
    if (cp >= 32 && cp <= 126) {
        for (int row = 0; row < 16; row++) {
            unsigned v = asc8x16[cp - 32][row];
            if (v) for (int col = 0; col < 8; col++) if (v & (0x80u >> col)) px(x + col, y + row, color);
        }
        return 1;
    }
    g14_t g;
    if (get14(cp, &g) != 0) {
        for (int i = 1; i < 14; i++) { px(x + i, y + 2, color); px(x + i, y + 13, color); }
        for (int j = 2; j <= 13; j++) { px(x + 1, y + j, color); px(x + 14, y + j, color); }
        return 2;
    }
    const rc_t *e = px == vga_put_pixel ? render14(cp) : 0;
    if (e) { vga_blit_mono(x, y, e->rows, 16, color); return 2; }
    for (int row = 0; row < 16; row++) {
        unsigned v = ((unsigned)g.bits[row * 2] << 8) | g.bits[row * 2 + 1];
        if (v) for (int col = 0; col < 16; col++) if (v & (0x8000u >> col)) px(x + col, y + row, color);
    }
    return 2;
}
int vga_draw_cell_char(int x, int y, uint32_t cp, unsigned char color) { extern void vga_put_pixel(int, int, unsigned char); return font14_cell_char(vga_put_pixel, x, y, cp, color); }

int font14_text_width(const char *utf8)
{
    int w = 0;
    for (uint32_t cp; (cp = font_utf8_next(&utf8)) != 0; ) { g14_t g; w += get14(cp, &g) == 0 ? g.w : (cp < 0x2E80 ? 8 : UI14_ADV); }
    return w;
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

void font24_cache_flush(void) { for (int i = 0; i < GC_N; i++) g_gc[i].key = 0; for (int i = 0; i < RC_N; i++) g_rc[i].key = 0; }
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
int vga_draw_text14(int x, int y, const char *utf8, unsigned char color) { return font14_draw_text_with(vga_put_pixel, x, y, utf8, color); }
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
