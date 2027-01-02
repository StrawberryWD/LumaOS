/* kernel/ime/ime.c - Period 3. Dictionary format: tools/mkime.py. */
#include "ime.h"
#include "zhuyin_tab.h"
#define RAW_MAX 48
typedef struct { char py[RAW_MAX + 1]; uint8_t tone[RAW_MAX + 1]; uint8_t raw_end[RAW_MAX + 1]; int n; } parsed_t;

static int same(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) if (!a[i] || a[i] != b[i]) return 0; return !a[n]; }

/* turn keys into pinyin letters; tone[i] = tone typed after letter i-1 (0 none); raw_end[i] = keys covering i letters */
static void parse(int mode, const char *raw, parsed_t *p)
{
    p->n = 0;
    for (int i = 0; i <= RAW_MAX; i++) p->tone[i] = p->raw_end[i] = 0;
    if (mode != IME_ZHUYIN) {
        for (int i = 0; raw[i] && i < RAW_MAX; i++) {
            char c = raw[i];
            if (c >= 'a' && c <= 'z') { p->py[p->n++] = c; p->raw_end[p->n] = (uint8_t)(i + 1); }
            else if (c >= '1' && c <= '5' && p->n && mode != IME_PINYIN) { p->tone[p->n] = (uint8_t)(c - '0'); p->raw_end[p->n] = (uint8_t)(i + 1); }
            else break;
        }
    } else {
        int start = 0;
        for (int i = 0; raw[i] && i < RAW_MAX; i++) {
            char c = raw[i];
            int t = c == ' ' ? 1 : c == '6' ? 2 : c == '3' ? 3 : c == '4' ? 4 : c == '7' ? 5 : 0;
            if (!t) continue;
            const char *py = 0;
            for (unsigned k = 0; k < sizeof zhuyin_tab / sizeof zhuyin_tab[0]; k++)
                if (same(zhuyin_tab[k].keys, raw + start, i - start)) { py = zhuyin_tab[k].py; break; }
            if (!py) break;
            while (*py && p->n < RAW_MAX) p->py[p->n++] = *py++;
            p->tone[p->n] = (uint8_t)t; p->raw_end[p->n] = (uint8_t)(i + 1);
            start = i + 1;
        }
    }
    p->py[p->n] = 0;
}

static const uint8_t *record(const uint8_t *d, uint32_t i)
{
    const uint8_t *o = d + 8 + 4 * i;
    return d + (o[0] | (uint32_t)o[1] << 8 | (uint32_t)o[2] << 16 | (uint32_t)o[3] << 24);
}
/* compare a record key with the first len letters: <0, 0 (key starts with them), >0 */
static int cmp_prefix(const uint8_t *r, const char *s, int len)
{
    for (int i = 0; i < len; i++) {
        if (i >= r[0]) return -1;
        if (r[6 + i] != (uint8_t)s[i]) return r[6 + i] - (uint8_t)s[i];
    }
    return 0;
}
/* keep `out` ordered by score within [from, max) */
static int insert(ime_cand_t *out, int from, int n, int max, ime_cand_t c)
{
    for (int i = 0; i < n; i++) {                                     /* the same word once */
        if (out[i].len != c.len) continue;
        int k = 0;
        while (k < c.len && out[i].text[k] == c.text[k]) k++;
        if (k == c.len) return n;
    }
    int i = n;
    while (i > from && out[i - 1].score < c.score) i--;
    if (i >= max) return n;
    if (n < max) n++;
    for (int k = n - 1; k > i; k--) out[k] = out[k - 1];
    out[i] = c;
    return n;
}

int ime_query(const uint8_t *dict, int mode, const char *raw, ime_cand_t *out, int max)
{
    parsed_t p;
    parse(mode, raw, &p);
    if (!p.n || dict[0] != 'L' || dict[1] != 'I') return 0;
    uint32_t count = dict[4] | (uint32_t)dict[5] << 8 | (uint32_t)dict[6] << 16 | (uint32_t)dict[7] << 24;
    int trad = mode == IME_ZHUYIN || mode == IME_PINYIN_TONE_TC, toned = mode != IME_PINYIN, n = 0;
    /* pass 0: words spelled exactly by all letters; pass 1 (no tones): words still being typed; then shorter prefixes */
    for (int pass = 0; pass <= p.n; pass++) {
        int len = pass == 0 ? p.n : pass == 1 ? p.n : p.n - (pass - 1), predict = pass == 1, from = n;
        if (len < 1 || (predict && (toned || p.n < 2))) continue;
        uint32_t lo = 0, hi = count;
        while (lo < hi) { uint32_t m = (lo + hi) / 2; if (cmp_prefix(record(dict, m), p.py, len) < 0) lo = m + 1; else hi = m; }
        for (uint32_t i = lo; i < count; i++) {
            const uint8_t *r = record(dict, i);
            if (cmp_prefix(r, p.py, len) != 0) break;
            if (predict ? r[0] == len : r[0] != len) continue;
            int nsyl = r[1];
            const uint8_t *ends = r + 6 + r[0], *tones = ends + nsyl, *sc = tones + nsyl;
            if (toned) {                              /* every syllable needs its tone, exactly at its end */
                int s = 0, ok = 1;
                for (int k = 1; k <= len && ok; k++) {
                    if (s < nsyl && ends[s] == k) { ok = p.tone[k] == tones[s]; s++; }
                    else ok = p.tone[k] == 0;
                }
                if (!ok) continue;
            }
            ime_cand_t c = { trad ? sc + r[4] : sc, trad ? r[5] : r[4], p.raw_end[len], (uint16_t)(r[2] | r[3] << 8) };
            n = insert(out, from, n, predict && from + 3 < max ? from + 3 : max, c);
        }
    }
    return n;
}
