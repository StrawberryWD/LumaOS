/* kernel/lib/font24.h - LumaOS 5.1 - DAY93: the 24-dot Chinese bitmap fonts (asc24.bin + hzk24.bin) loaded into RAM.
 *
 * Where they live: a fixed arena [0x00800000, 0x008A8000) (672 KB, = the first 168 frames of the old 8 MB..16 MB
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
#define FONT24_ARENA_SIZE   0x000A8000u
#define ASC24_BYTES         12288u
#define HZK24_BYTES         636192u
#define HZK24_PART_BYTES    159048u
#define HZK24_PARTS         4u

#include "../fs/lmfs/lmfs.h"
int         font24_load_cd(void);                 /* 0 = loaded and validated, <0 = failed (the 8x8 font keeps working) */
int         font24_load_hd(lmfs_fs_t *lf);
int         font24_ready(void);                   /* 1 once both files are in the arena */
unsigned    font24_checksum(void);                /* FNV-1a-32 over asc24 + hzk24 (tools/mkfont24.py --check prints crc32 of each) */
const char *font24_source(void);

/* DAY94: glyph lookup. cp = Unicode code point. ASCII (32..126) -> asc24 (12x24); GB2312 characters (hanzi, full-width
 * punctuation, symbols; ~7400) -> hzk24 (24x24). bits = rows of ceil(w/8) bytes, MSB = leftmost pixel. */
typedef struct { int w, h, bytes_per_row; const uint8_t *bits; } glyph24_t;
int      font_get_glyph(uint32_t cp, glyph24_t *g);    /* 0 = found, -1 = not available (font not loaded / no such glyph) */
uint32_t font_utf8_next(const char **s);                /* decode one UTF-8 character and advance; invalid bytes decode as U+FFFD; 0 at end */
#endif
