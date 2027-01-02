/* kernel/ime/ime.h - Period 3: Chinese input engine. No dependencies: also compiled on the host by the tests. */
#ifndef LUMA_IME_H
#define LUMA_IME_H
#include <stdint.h>
enum { IME_PINYIN, IME_PINYIN_TONE, IME_ZHUYIN, IME_PINYIN_TONE_TC };
typedef struct { const uint8_t *text; int len; int used; uint16_t score; } ime_cand_t;   /* used = raw keys consumed */
/* raw = the keys typed so far (a-z; tone digits; Dachen keys incl. space in Zhuyin mode). Returns the candidate count. */
int ime_query(const uint8_t *dict, int mode, const char *raw, ime_cand_t *out, int max);
#endif
