/* kernel/lib/font24.h - LumaOS 5.1 - DAY93: the 24-dot Chinese bitmap fonts (asc24.bin + hzk24.bin) loaded into RAM.
 *
 * Where they live: a fixed arena [0x00800000, 0x00A00000) (2 MB, = the first 512 frames of the old 8 MB..16 MB
 * page-frame pool; pmm.h's PMM_BASE moved up by the same amount). The arena is below 16 MB, so it is identity-mapped in
 * every page directory and the GUI can read glyphs while any process is running. Layout:  [0, 12288) asc24.bin,
 * [12288, 12288+636192) hzk24.bin.
 *   live mode      : CD0 FONTS/ASC24.BIN + FONTS/HZK24.BIN  (read straight from the ISO in 64 KB chunks)
 *   installed mode : HD0 System/Fonts/asc24.bin + hzk24.bin.0..3 (LMFS 1.0 files max 264 KB, so the installer splits hzk24)
 * Formats: see tools/mkfont24.py (ASC24: 256 x 48 B, 12x24, 2 B/row; HZK24: 94x94 x 72 B, 24x24, 3 B/row, GB2312 area/position). */
#ifndef LUMA_FONT24_H
#define LUMA_FONT24_H

#include <stdint.h>

#define FONT24_ARENA        0x00800000u
#define FONT24_ARENA_SIZE   0x00300000u   /* 3 MB (DAY99: + the 14 px UI fonts 729792 B). DAY97: 2 MB: asc24 (18688) + hzk24 (636192) + hzk24t (986832) all resident = 1641712 B */
#define ASC24_BYTES         18688u        /* 256 width bytes + 256 glyphs x 72 B (proportional ASCII, lambda x 24) */
#define ASC14_BYTES         8448u         /* DAY99: 256 widths + 256 x 32 B (16 rows x 2 B) */
#define HZK24_BYTES         636192u
#define HZK24_PART_BYTES    159048u

#include "../fs/lmfs/lmfs.h"
int         font24_load_cd(void);                 /* 0 = loaded and validated, <0 = failed (the 8x8 font keeps working) */
int         font24_load_hd(lmfs_fs_t *lf);
int         font24_select(const char *id);        /* "zh-CN" | "zh-TW": swap the CJK font (0 = ok) */
const char *font24_charset(void);
int         font24_ready(void);                   /* 1 once both files are in the arena */
unsigned    font24_checksum(void);                /* FNV-1a-32 over asc24 + hzk24 (tools/mkfont24.py --check prints crc32 of each) */
const char *font24_source(void);

/* DAY94: glyph lookup. cp = Unicode code point. ASCII (32..126) -> asc24 (12x24); GB2312 characters (hanzi, full-width
 * punctuation, symbols; ~7400) -> hzk24 (24x24). bits = rows of ceil(w/8) bytes, MSB = leftmost pixel. */
typedef struct { int w, h, bytes_per_row; const uint8_t *bits; } glyph24_t;   /* w is per glyph: ASCII proportional (3..24), hanzi 24 */
int      font_get_glyph(uint32_t cp, glyph24_t *g);    /* 0 = found, -1 = not available (font not loaded / no such glyph) */
uint32_t font_utf8_next(const char **s);                /* decode one UTF-8 character and advance; invalid bytes decode as U+FFFD; 0 at end */

/* DAY95: drawing. The 24-dot text is drawn pixel by pixel through a callback (screen: vga_put_pixel; user-window canvas: its clipped put). */
typedef void (*font24_px_fn)(int x, int y, unsigned char color);
int font24_draw_glyph_with(font24_px_fn px, int x, int y, uint32_t cp, unsigned char color);   /* returns advance (ASCII: its own width, hanzi 24); a missing glyph = hollow box */
int font24_draw_text_with(font24_px_fn px, int x, int y, const char *utf8, unsigned char color); /* '\n' = next line (26 px) */
int font24_text_width(const char *utf8);
int vga_draw_text24(int x, int y, const char *utf8, unsigned char color);
/* DAY97: the same glyphs scaled to H px high (GUI title bars / menus use 14); fallback: active charset, then the other, then a box */
int font24_draw_text_scaled_with(font24_px_fn px, int x, int y, const char *utf8, unsigned char color, int H);
int font24_text_width_scaled(const char *utf8, int H);
/* DAY99: crisp 14 px UI font (hinted FreeType bitmaps in 16x16 cells, tools/mkfont14.py); same fallback rule (active charset, then the other, then a box) */
int font14_ready(void);
int vga_draw_cell_char(int x, int y, uint32_t cp, unsigned char color);   /* DAY99: terminal cell (8x16); returns cells used (1 ASCII / 2 CJK) */
int font14_draw_text_with(font24_px_fn px, int x, int y, const char *utf8, unsigned char color);   /* y = top of the 16-row cell; returns the advance */
int font14_text_width(const char *utf8);
int vga_draw_text14(int x, int y, const char *utf8, unsigned char color);
void font24_cache_flush(void);                                        /* DAY98: glyph cache (scaled bitmaps) */
void font24_cache_stats(unsigned *hits, unsigned *misses);
void font24_bench(int iters, unsigned *cold_ms, unsigned *warm_ms);
int vga_draw_text_scaled(int x, int y, const char *utf8, unsigned char color, int H);
#endif
