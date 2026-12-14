/* kernel/shell/cmd/livecd.c - DAY62: `mounts` and `cdinfo`.
 *   mounts   the VFS mount table: slot name -> filesystem type (IDE0..IDE3 on a hard-disk boot,
 *            RAM0 (+CD0 from Day 63) on a live CD)
 *   cdinfo   boot medium, the BIOS boot info block, every ATAPI drive found, which one is the boot CD */
#include "../../lib/i18n.h"
#include "../../gui/gui.h"   /* DAY98b: g_hidpi / gui_set_hidpi */
#include "../../core/kernel.h"
#include "../../core/bootinfo.h"
#include "../../core/live.h"
#include "../../core/config.h"
#include "../../lib/font24.h"
#include "../../lib/string.h"
#include "../../drivers/block/atapi.h"
#include "../../fs/vfs/vfs.h"
#include "../shell.h"

void cmd_mounts(terminal_t *t, int argc, char **argv)
{
    (void)argc; (void)argv;
    char b[96];
    terminal_newline(t);
    if (vfs_mount_count == 0) { terminal_puts(t, "(nothing mounted)\n", TERM_COL_DEFAULT); return; }
    for (uint32_t i = 0; i < vfs_mount_count; i++) {
        char nm[16], fn[16];       /* the kernel snprintf has no %-6s padding: pad by hand */
        int k = 0;
        for (const char *p = vfs_mounts[i].name; *p && k < 6; p++) nm[k++] = *p;
        while (k < 6) nm[k++] = ' ';
        nm[k] = 0;
        k = 0;
        for (const char *p = vfs_mounts[i].fs->name; *p && k < 8; p++) fn[k++] = *p;
        while (k < 8) fn[k++] = ' ';
        fn[k] = 0;
        snprintf(b, sizeof b, "  %s  %s%s\n", nm, fn, vfs_mounts[i].fs->root == vfs_root ? "  (current root)" : "");
        terminal_puts(t, b, TERM_COL_DEFAULT);
    }
}

void cmd_cdinfo(terminal_t *t, int argc, char **argv)
{
    (void)argc; (void)argv;
    char b[112];
    terminal_newline(t);
    snprintf(b, sizeof b, "Boot medium : %s\n", boot_media_name());
    terminal_puts(t, b, TERM_COL_INFO);
    if (g_boot.valid) {
        snprintf(b, sizeof b, "BIOS drive  : 0x%02X\n", (unsigned)g_boot.drive);
        terminal_puts(t, b, TERM_COL_DEFAULT);
        if (g_boot.media == BOOT_MEDIA_CD) {
            snprintf(b, sizeof b, "ISO         : %u sectors of 2048 B\n", (unsigned)g_boot.iso_sectors);
            terminal_puts(t, b, TERM_COL_DEFAULT);
            snprintf(b, sizeof b, "Kernel      : LBA %u, %u bytes\n", (unsigned)g_boot.kernel_lba, (unsigned)g_boot.kernel_bytes);
            terminal_puts(t, b, TERM_COL_DEFAULT);
            snprintf(b, sizeof b, "LMFS image  : LBA %u, %u bytes%s\n", (unsigned)g_boot.lmfs_lba, (unsigned)g_boot.lmfs_bytes,
                     live_ram_mounted() ? "  -> RAM0" : "");
            terminal_puts(t, b, TERM_COL_DEFAULT);
        }
    }
    int n = atapi_count();
    snprintf(b, sizeof b, "ATAPI drives: %d\n", n);
    terminal_puts(t, b, TERM_COL_DEFAULT);
    for (int i = 0; i < n; i++) {
        snprintf(b, sizeof b, "  cd%d  %s  \"%s\"%s\n", i, atapi_position(i), atapi_model(i),
                 i == live_cd_index() ? "  <- boot CD" : "");
        terminal_puts(t, b, TERM_COL_DEFAULT);
    }
}

/* `font`: where the glyphs in use came from (+ checksum, the same number tools/mkfont.py prints) */
void cmd_font(terminal_t *t, int argc, char **argv)
{
    char b[96];
    terminal_newline(t);
    if (argc >= 2 && !strcmp(argv[1], "-b")) {            /* DAY98: glyph cache benchmark */
        if (!font24_ready()) { terminal_puts(t, "font: the 24-dot fonts are not loaded\n", TERM_COL_ERROR); return; }
        unsigned cold, warm; font24_bench(300, &cold, &warm);
        snprintf(b, sizeof b, "300 rounds of 3 labels @14px: cold (no cache) %u ms, warm (cached) %u ms\n", cold, warm);
        terminal_puts(t, b, TERM_COL_INFO);
        return;
    }
    snprintf(b, sizeof b, "Font source : %s\n", font_source());
    terminal_puts(t, b, TERM_COL_INFO);
    snprintf(b, sizeof b, "Glyphs      : 95 (ASCII 32..126), 8x8\n");
    terminal_puts(t, b, TERM_COL_DEFAULT);
    snprintf(b, sizeof b, "Checksum    : 0x%08X\n", font_checksum());
    terminal_puts(t, b, TERM_COL_DEFAULT);
    /* DAY93: the 24-dot Chinese fonts */
    if (font24_ready()) {
        snprintf(b, sizeof b, "Font24      : %s [%s]\n", font24_source(), font24_charset());
        terminal_puts(t, b, TERM_COL_INFO);
        snprintf(b, sizeof b, "  asc24 proportional x24, hzk24 24x24 (GB2312 94x94), checksum 0x%08X\n", font24_checksum());
        terminal_puts(t, b, TERM_COL_DEFAULT);
        unsigned gh, gm; font24_cache_stats(&gh, &gm);
        snprintf(b, sizeof b, "  glyph cache : %u hits, %u misses (512 entries, direct-mapped)\n", gh, gm);
        terminal_puts(t, b, TERM_COL_DEFAULT);
    } else terminal_puts(t, "Font24      : not loaded\n", TERM_COL_ERROR);
}

/* `config`: what ETC/LUMAOS.CFG said */
void cmd_config(terminal_t *t, int argc, char **argv)
{
    (void)argc; (void)argv;
    char b[96];
    terminal_newline(t);
    snprintf(b, sizeof b, "Config source: %s%s\n", g_cfg.source, g_cfg.loaded ? "" : "  (no file)");
    terminal_puts(t, b, TERM_COL_INFO);
    snprintf(b, sizeof b, "  theme         : %s\n", g_cfg.theme == CFG_UNSET ? "(unset)" : g_cfg.theme ? "light" : "dark");
    terminal_puts(t, b, TERM_COL_DEFAULT);
    if (g_cfg.width == CFG_UNSET) snprintf(b, sizeof b, "  resolution    : (unset)\n");
    else snprintf(b, sizeof b, "  resolution    : %dx%d\n", g_cfg.width, g_cfg.height);
    terminal_puts(t, b, TERM_COL_DEFAULT);
    snprintf(b, sizeof b, "  desktop_icons : %s\n", g_cfg.desktop_icons == CFG_UNSET ? "(unset)" : g_cfg.desktop_icons ? "1" : "0");
    terminal_puts(t, b, TERM_COL_DEFAULT);
    snprintf(b, sizeof b, "  hostname      : %s\n", g_cfg.hostname[0] ? g_cfg.hostname : "(unset)");
    terminal_puts(t, b, TERM_COL_DEFAULT);
    snprintf(b, sizeof b, "  lines %d, keys %d, errors %d\n", g_cfg.lines, g_cfg.keys, g_cfg.errors);
    terminal_puts(t, b, TERM_COL_DEFAULT);
    for (int i = 0; i < g_cfg.n_unknown; i++) {
        snprintf(b, sizeof b, "  unknown key   : %s\n", g_cfg.unknown[i]);
        terminal_puts(t, b, TERM_COL_ERROR);
    }
}

/* DAY94 `glyph X` / `glyph U+4E2D` / `glyph 中` (UTF-8): print the glyph as '#' / '.' art. Needs the 24-dot fonts (see `font`). */
void cmd_glyph(terminal_t *t, int argc, char **argv)
{
    terminal_newline(t);
    if (argc < 2) { terminal_puts(t, "usage: glyph <char> | glyph U+<hex> | glyph -t\n", TERM_COL_ERROR); return; }
    if (!strcmp(argv[1], "-t")) {                          /* self-test: UTF-8 decoder + every GB2312 table entry resolves to a glyph with pixels */
        int bad = 0, n = 0;
        const char *u1 = "A\xC2\xB7\xE4\xB8\xAD\xF0\x9F\x98\x80", *p = u1;       /* A  ·  中  U+1F600 */
        uint32_t want[] = { 'A', 0xB7, 0x4E2D, 0x1F600, 0 };
        for (int i = 0; i < 5; i++) { uint32_t c = font_utf8_next(&p); n++; if (c != want[i]) bad++; }
        const char *u2 = "\xE4\xB8"; p = u2; n++; if (font_utf8_next(&p) != 0xFFFD) bad++;      /* truncated */
        const char *u3 = "\xFF"; p = u3;          n++; if (font_utf8_next(&p) != 0xFFFD) bad++;   /* invalid lead byte */
        int found = 0, blank = 0;
        for (uint32_t cp = 0x80; cp < 0x10000; cp++) {
            glyph24_t g;
            if (font_get_glyph(cp, &g) != 0) continue;
            found++;
            int any = 0; for (int i = 0; i < g.h * g.bytes_per_row; i++) if (g.bits[i]) { any = 1; break; }
            if (!any) blank++;
        }
        char b[96];
        snprintf(b, sizeof b, "utf8 %d checks, %d bad; GB2312 glyphs found %d (blank %d)\n", n, bad, found, blank);
        terminal_puts(t, b, bad ? TERM_COL_ERROR : TERM_COL_INFO);
        return;
    }
    uint32_t cp = 0;
    const char *a = argv[1];
    if ((a[0] == 'U' || a[0] == 'u') && a[1] == '+') {
        for (a += 2; *a; a++) {
            int d = (*a >= '0' && *a <= '9') ? *a - '0' : (*a >= 'a' && *a <= 'f') ? *a - 'a' + 10 : (*a >= 'A' && *a <= 'F') ? *a - 'A' + 10 : -1;
            if (d < 0) { terminal_puts(t, "glyph: bad hex code point\n", TERM_COL_ERROR); return; }
            cp = cp * 16 + (uint32_t)d;
        }
    } else { const char *p = a; cp = font_utf8_next(&p); }
    glyph24_t g;
    if (font_get_glyph(cp, &g) != 0) { terminal_puts(t, "glyph: not available (fonts not loaded, or no such character in asc24/GB2312)\n", TERM_COL_ERROR); return; }
    char b[64];
    snprintf(b, sizeof b, "U+%04X  %dx%d\n", (unsigned)cp, g.w, g.h);
    terminal_puts(t, b, TERM_COL_INFO);
    int y0 = 0, y1 = g.h;                                  /* optional 3rd argument: 0 = upper half, 1 = lower half (the console has only 25 lines) */
    if (argc >= 3) { if (argv[2][0] == '0') y1 = g.h / 2; else y0 = g.h / 2; }
    for (int y = y0; y < y1; y++) {
        char row[40]; int n = 0;
        for (int x = 0; x < g.w; x++) row[n++] = (g.bits[y * g.bytes_per_row + x / 8] >> (7 - (x & 7))) & 1 ? '#' : '.';
        row[n++] = '\n'; row[n] = 0;
        terminal_puts(t, row, TERM_COL_DEFAULT);
    }
}

/* DAY96 `lang` / `lang zh-CN` / `lang zh-TW`: show or switch the 24-dot CJK font (Simplified GB2312 / Traditional Big5). */
void cmd_lang(terminal_t *t, int argc, char **argv)
{
    terminal_newline(t);
    char b[96];
    if (argc >= 2) {
        int r = font24_select(argv[1]);
        if (r == -2) { terminal_puts(t, "lang: unknown language (zh-CN | zh-TW)\n", TERM_COL_ERROR); return; }
        if (r < 0)   { snprintf(b, sizeof b, "lang: cannot load the font (error %d), keeping the old one\n", r); terminal_puts(t, b, TERM_COL_ERROR); return; }
    }
    snprintf(b, sizeof b, "language: %s  (font checksum 0x%08x)\n", font24_charset(), font24_checksum());
    terminal_puts(t, b, TERM_COL_INFO);
}

/* DAY97: `ui` shows / sets the language of the built-in GUI text (title bars, menus, dock tooltips): `ui en` | `ui zh`.
 * Chinese uses the charset chosen by `lang` (zh-CN Simplified, zh-TW Traditional). */
/* DAY99: fixed sample lines so the CJK terminal can be tested without typing Chinese (the keyboard has no IME yet) */
void cmd_zhtext(terminal_t *t, int argc, char **argv)
{
    (void)argc; (void)argv;
    terminal_puts(t, "\n中文终端 Chinese terminal ABC abc 123\n", TERM_COL_DEFAULT);
    terminal_puts(t, "繁體終端 體 (zh-TW) 终端 (zh-CN)\n", TERM_COL_INFO);
    terminal_puts(t, "一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十一二三四五六七八九十 wrap test\n", TERM_COL_SUCCESS);
}

void cmd_ui(terminal_t *t, int argc, char **argv)
{
    terminal_newline(t);
    if (argc >= 2) {
        if (!strcmp(argv[1], "hidpi")) {                      /* DAY98b: bigger chrome text */
            if (argc < 3 || (strcmp(argv[2], "on") && strcmp(argv[2], "off"))) { terminal_puts(t, "ui: usage: ui hidpi on|off\n", TERM_COL_ERROR); return; }
            gui_set_hidpi(!strcmp(argv[2], "on"));
            terminal_puts(t, g_hidpi ? "ui hidpi: on\n" : "ui hidpi: off\n", TERM_COL_INFO);
            return;
        }
        int zh = !strcmp(argv[1], "zh");
        if (!zh && strcmp(argv[1], "en")) { terminal_puts(t, "ui: usage: ui [en|zh|hidpi on|off]\n", TERM_COL_ERROR); return; }
        if (ui_set_lang(zh) != 0) { terminal_puts(t, "ui: the Chinese font is not loaded\n", TERM_COL_ERROR); return; }
    }
    terminal_puts(t, ui_is_zh() ? "ui language: zh\n" : "ui language: en\n", TERM_COL_INFO);
}
