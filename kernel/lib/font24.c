/* kernel/lib/font24.c - DAY93: load asc24.bin / hzk24.bin into the font arena. See font24.h. */
#include "font24.h"
#include "string.h"
#include "../core/kernel.h"
#include "../fs/iso9660/iso9660.h"
#include "../fs/lmfs/lmfs.h"

static int  g_ready;
static char g_src[40] = "(not loaded)";
static unsigned g_sum;

static uint8_t *asc_base(void) { return (uint8_t *)(uintptr_t)FONT24_ARENA; }
static uint8_t *hzk_base(void) { return (uint8_t *)(uintptr_t)(FONT24_ARENA + ASC24_BYTES); }

static int nonblank(const uint8_t *p, unsigned n) { for (unsigned i = 0; i < n; i++) if (p[i]) return 1; return 0; }

/* the loaded data must really look like the two fonts: 'A' and the GB2312 character 中 (D6D0) have pixels, the space is blank */
static int validate(void)
{
    if (!asc_base()['A'] || !asc_base()[' '] || !nonblank(asc_base() + 256 + 'A' * 72, 72) || nonblank(asc_base() + 256 + ' ' * 72, 72)) return -1;
    if (!nonblank(hzk_base() + ((0xD6 - 0xA1) * 94 + (0xD0 - 0xA1)) * 72, 72)) return -1;
    return 0;
}

static void finish(const char *src)
{
    unsigned h = 2166136261u;
    const uint8_t *a = asc_base();
    for (unsigned i = 0; i < ASC24_BYTES + HZK24_BYTES; i++) h = (h ^ a[i]) * 16777619u;   /* arena is contiguous: asc then hzk */
    g_sum = h;
    strncpy(g_src, src, sizeof g_src - 1); g_src[sizeof g_src - 1] = 0;
    g_ready = 1;
}

int font24_load_cd(void)
{
    g_ready = 0;
    if (iso9660_read_file("FONTS/ASC24.BIN", asc_base(), ASC24_BYTES) != (int)ASC24_BYTES) return -1;
    iso_entry_t e;
    if (iso9660_lookup("FONTS/HZK24.BIN", &e) != 0 || e.size != HZK24_BYTES) return -2;
    for (uint32_t pos = 0; pos < HZK24_BYTES; ) {
        uint32_t n = HZK24_BYTES - pos < 65536u ? HZK24_BYTES - pos : 65536u;
        int r = iso9660_read(&e, pos, hzk_base() + pos, n);
        if (r != (int)n) return -3;
        pos += n;
    }
    if (validate() != 0) return -4;
    finish("CD0/FONTS/ASC24.BIN+HZK24.BIN");
    return 0;
}

/* read a whole LMFS file of exactly `want` bytes into buf */
static int read_exact(lmfs_fs_t *fs, const char *path, void *buf, uint32_t want)
{
    uint32_t ino; lmfs_inode_t n;
    if (lmfs_resolve_path(fs, LMFS_ROOT_INODE_NUM, path, &ino) != 0) return -1;
    if (lmfs_read_inode(fs, ino, &n) != 0 || n.type != LMFS_TYPE_FILE || n.file_size != want) return -1;
    return lmfs_read(fs, ino, buf, want, 0) == (int)want ? (int)want : -1;
}

int font24_load_hd(lmfs_fs_t *lf)
{
    g_ready = 0;
    if (read_exact(lf, "System/Fonts/asc24.bin", asc_base(), ASC24_BYTES) != (int)ASC24_BYTES) return -1;
    char nm[] = "System/Fonts/hzk24.bin.0";
    for (uint32_t part = 0; part < HZK24_PARTS; part++) {
        nm[sizeof nm - 2] = (char)('0' + part);
        if (read_exact(lf, nm, hzk_base() + part * HZK24_PART_BYTES, HZK24_PART_BYTES) != (int)HZK24_PART_BYTES) return -2 - (int)part;
    }
    if (validate() != 0) return -7;
    finish("HD0/System/Fonts/asc24.bin+hzk24.bin.0-3");
    return 0;
}

int         font24_ready(void)    { return g_ready; }
unsigned    font24_checksum(void) { return g_sum; }
const char *font24_source(void)   { return g_src; }

/* ---- DAY94/95: glyph lookup ------------------------------------------------------------------------------------ */
#include "charmap.h"

/* the active CJK charset: Unicode -> glyph index in O(1) (two-level page table, tools/mkcharmap.py).  Traditional Chinese
 * later = another charmap_t + its own font file, selected here; nothing else in the lookup path changes. */
static const charmap_t *g_cjk = &charmap_gb2312;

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
