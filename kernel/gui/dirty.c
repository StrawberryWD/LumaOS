/* kernel/gui/dirty.c - DAY107. No dependencies, so tests/day107_test_dirty.py also compiles it on the host. */
#include "dirty.h"
static rect_t g_r[DIRTY_MAX];
static int g_n, g_full = 1, g_w, g_h;           /* starts full: the first frame draws everything */

void dirty_reset(int w, int h) { g_w = w; g_h = h; g_n = 0; g_full = 0; }
void dirty_all(void) { g_full = 1; g_n = 0; }
int  dirty_is_full(void) { return g_full; }

unsigned dirty_area(void)
{
    if (g_full) return (unsigned)(g_w * g_h);
    unsigned a = 0;
    for (int i = 0; i < g_n; i++) a += (unsigned)(g_r[i].w * g_r[i].h);
    return a;
}

void dirty_add(int x, int y, int w, int h)
{
    if (g_full) return;
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > g_w) x1 = g_w;
    if (y1 > g_h) y1 = g_h;
    if (x1 <= x || y1 <= y) return;
    for (int i = 0; i < g_n; ) {                 /* merge while the union costs at most 1.25 x the two areas */
        rect_t *r = &g_r[i];
        int rx1 = r->x + r->w, ry1 = r->y + r->h;
        if (x <= rx1 && r->x <= x1 && y <= ry1 && r->y <= y1) {
            int ux = x < r->x ? x : r->x, uy = y < r->y ? y : r->y;
            int ux1 = x1 > rx1 ? x1 : rx1, uy1 = y1 > ry1 ? y1 : ry1;
            if ((ux1 - ux) * (uy1 - uy) * 4 <= ((x1 - x) * (y1 - y) + r->w * r->h) * 5) {
                x = ux; y = uy; x1 = ux1; y1 = uy1;
                g_r[i] = g_r[--g_n]; i = 0; continue;
            }
        }
        i++;
    }
    if (g_n == DIRTY_MAX) { dirty_all(); return; }
    g_r[g_n].x = x; g_r[g_n].y = y; g_r[g_n].w = x1 - x; g_r[g_n].h = y1 - y; g_n++;
    if (dirty_area() * 5u > (unsigned)(g_w * g_h) * 3u) dirty_all();     /* > 60 % of the screen */
}

int dirty_covers(int x, int y)
{
    if (g_full) return 1;
    for (int i = 0; i < g_n; i++)
        if (x >= g_r[i].x && x < g_r[i].x + g_r[i].w && y >= g_r[i].y && y < g_r[i].y + g_r[i].h) return 1;
    return 0;
}

int dirty_count(void) { return g_full ? 0 : g_n; }
rect_t dirty_get(int i) { return g_r[i]; }
