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
    if (!nonblank(asc_base() + 'A' * 48, 48) || nonblank(asc_base() + ' ' * 48, 48)) return -1;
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

/* ---- DAY94: glyph lookup --------------------------------------------------------------------------------------- */
#include "gb2312.h"

int font_get_glyph(uint32_t cp, glyph24_t *g)
{
    if (!g_ready) return -1;
    if (cp >= 32 && cp <= 126) {
        g->w = 12; g->h = 24; g->bytes_per_row = 2; g->bits = asc_base() + cp * 48u;
        return 0;
    }
    if (cp < 0x80 || cp > 0xFFFF) return -1;
    int lo = 0, hi = GB2312_COUNT - 1;
    while (lo <= hi) {                                    /* binary search in the sorted Unicode column */
        int mid = (lo + hi) / 2;
        if (gb2312_uni[mid] == cp) {
            g->w = 24; g->h = 24; g->bytes_per_row = 3; g->bits = hzk_base() + (uint32_t)gb2312_idx[mid] * 72u;
            return 0;
        }
        if (gb2312_uni[mid] < cp) lo = mid + 1; else hi = mid - 1;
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
