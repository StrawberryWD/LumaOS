/* kernel/lib/font24.c - DAY93: load asc24.bin / hzk24.bin into the font arena. See font24.h. */
#include "font24.h"
#include "string.h"
#include "../core/kernel.h"
#include "../fs/iso9660/iso9660.h"
#include "../fs/lmfs/lmfs.h"

static int  g_ready;
static char g_src[48] = "(not loaded)";
static unsigned g_sum;

/* Charsets: each = Unicode map (tools/mkcharmap.py) + the CJK font file(s). Both fonts are on the media; only the ACTIVE one is in RAM
 * (arena = asc24 + the bigger font), `font24_select()` swaps it. */
#include "charmap.h"
typedef struct { const char *id; const charmap_t *map; const char *cd_name, *hd_name; uint32_t glyphs; } charset_t;
static const charset_t g_sets[] = {
    { "zh-CN", &charmap_gb2312, "FONTS/HZK24.BIN",  "System/Fonts/hzk24.bin",  94 * 94 },
    { "zh-TW", &charmap_big5,   "FONTS/HZK24T.BIN", "System/Fonts/hzk24t.bin", 13706 },
};
#define N_SETS ((int)(sizeof g_sets / sizeof g_sets[0]))
static int g_set;                                        /* active charset index */
static const charmap_t *g_cjk = &charmap_gb2312;
static int g_medium;                                     /* 0 none, 1 CD0, 2 HD0 */
static lmfs_fs_t *g_lf;

static uint8_t *asc_base(void) { return (uint8_t *)(uintptr_t)FONT24_ARENA; }
static uint8_t *hzk_base(void) { return (uint8_t *)(uintptr_t)(FONT24_ARENA + ASC24_BYTES); }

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
    if (gi < 0 || (uint32_t)gi >= cs->glyphs || !nonblank(hzk_base() + (uint32_t)gi * 72, 72)) return -1;
    return 0;
}

static void finish(const char *src, const charset_t *cs)
{
    unsigned h = 2166136261u;
    const uint8_t *a = asc_base();
    for (unsigned i = 0; i < ASC24_BYTES + cs->glyphs * 72u; i++) h = (h ^ a[i]) * 16777619u;   /* arena is contiguous: asc then hzk */
    g_sum = h;
    strncpy(g_src, src, sizeof g_src - 1); g_src[sizeof g_src - 1] = 0;
    g_cjk = cs->map; g_ready = 1;
}

/* the CJK font of charset `cs` from the current medium */
static int load_hzk(const charset_t *cs)
{
    uint32_t total = cs->glyphs * 72u;
    if (g_medium == 1) {
        iso_entry_t e;
        if (iso9660_lookup(cs->cd_name, &e) != 0 || e.size != total) return -2;
        for (uint32_t pos = 0; pos < total; ) {
            uint32_t n = total - pos < 65536u ? total - pos : 65536u;
            if (iso9660_read(&e, pos, hzk_base() + pos, n) != (int)n) return -3;
            pos += n;
        }
    } else {            /* HD0: LMFS 1.0 files max 264 KB, the installer splits a font into name.0 .. name.N of HZK24_PART_BYTES (the last one shorter) */
        char nm[48]; size_t l = strlen(cs->hd_name);
        memcpy(nm, cs->hd_name, l);
        nm[l] = '.'; nm[l + 2] = 0;
        for (uint32_t part = 0, pos = 0; pos < total; part++, pos += HZK24_PART_BYTES) {
            uint32_t n = total - pos < HZK24_PART_BYTES ? total - pos : HZK24_PART_BYTES;
            nm[l + 1] = (char)('0' + part);
            if (read_exact(g_lf, nm, hzk_base() + pos, n) != (int)n) return -2 - (int)part;
        }
    }
    return validate(cs);
}

int font24_load_cd(void)
{
    g_ready = 0; g_medium = 1; g_set = 0;
    if (iso9660_read_file("FONTS/ASC24.BIN", asc_base(), ASC24_BYTES) != (int)ASC24_BYTES) return -1;
    int r = load_hzk(&g_sets[0]);
    if (r < 0) return r;
    finish("CD0/FONTS (zh-CN)", &g_sets[0]);
    return 0;
}

int font24_load_hd(lmfs_fs_t *lf)
{
    g_ready = 0; g_medium = 2; g_lf = lf; g_set = 0;
    if (read_exact(lf, "System/Fonts/asc24.bin", asc_base(), ASC24_BYTES) != (int)ASC24_BYTES) return -1;
    int r = load_hzk(&g_sets[0]);
    if (r < 0) return r;
    finish("HD0/System/Fonts (zh-CN)", &g_sets[0]);
    return 0;
}

/* switch the CJK charset ("zh-CN" Simplified / "zh-TW" Traditional): reloads the font file from the same medium. 0 = ok */
int font24_select(const char *id)
{
    if (!g_medium) return -1;
    for (int i = 0; i < N_SETS; i++) if (!strcmp(g_sets[i].id, id)) {
        int was = g_ready; g_ready = 0;
        int r = load_hzk(&g_sets[i]);
        if (r < 0) { if (was && load_hzk(&g_sets[g_set]) == 0) g_ready = 1; return r; }   /* keep the old font on failure */
        g_set = i;
        finish(g_medium == 1 ? "CD0/FONTS" : "HD0/System/Fonts", &g_sets[i]);
        { size_t n = strlen(g_src); memcpy(g_src + n, g_set ? " (zh-TW)" : " (zh-CN)", 9); }
        return 0;
    }
    return -2;
}
const char *font24_charset(void) { return g_sets[g_set].id; }

int         font24_ready(void)    { return g_ready; }
unsigned    font24_checksum(void) { return g_sum; }
const char *font24_source(void)   { return g_src; }

/* ---- DAY94/95: glyph lookup ------------------------------------------------------------------------------------ */
int font_get_glyph(uint32_t cp, glyph24_t *g)
{
    if (!g_ready) return -1;
    if (cp >= 32 && cp <= 126) {
        g->w = asc_base()[cp]; g->h = 24; g->bytes_per_row = 3; g->bits = asc_base() + 256 + cp * 72u;
        return 0;
    }
    int gi = charmap_lookup(g_cjk, cp);                  /* 2 array reads, no loop */
    if (gi < 0) return -1;
    g->w = 24; g->h = 24; g->bytes_per_row = 3; g->bits = hzk_base() + (uint32_t)gi * 72u;
    return 0;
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

extern void vga_put_pixel(int x, int y, unsigned char color);
int vga_draw_text24(int x, int y, const char *utf8, unsigned char color) { return font24_draw_text_with(vga_put_pixel, x, y, utf8, color); }
