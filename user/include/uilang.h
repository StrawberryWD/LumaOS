/* user/include/uilang.h - Day 113-119 Period 1: the UI language for user programs, and drawing of non-ASCII labels.
 * tr(en, zh-CN, zh-TW) picks a string; ui_text() keeps the 8x8 font for ASCII and uses the 14 px font otherwise. */
#ifndef LUMA_UILANG_H
#define LUMA_UILANG_H
#include "luma.h"
static int g_uilang;                                      /* 0 en, 1 zh-CN, 2 zh-TW */
static inline void uilang_init(void)
{
    char s[8] = "";
    if (sysinfo(3, s, sizeof s) > 0) g_uilang = !strcmp(s, "zh-TW") ? 2 : !strcmp(s, "zh-CN") ? 1 : 0;
}
static inline const char *tr(const char *en, const char *sc, const char *tc) { return g_uilang == 2 ? tc : g_uilang == 1 ? sc : en; }
static inline int has_high(const char *s) { for (; *s; s++) if ((unsigned char)*s >= 0x80) return 1; return 0; }
/* width in 8 px units: ASCII 1, any other character 2 */
static inline int text_units(const char *s)
{
    int n = 0;
    for (; *s; s++) n += (unsigned char)*s < 0x80 ? 1 : (unsigned char)*s >= 0xC0 ? 2 : 0;
    return n;
}
/* y is where 8x8 text would go */
static inline void ui_text(int x, int y, int color, const char *s)
{
    if (!has_high(s) || win_text14(x, y - 4, color, s) < 0) win_text(x, y, color, s);
}
#endif
