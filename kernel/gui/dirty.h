/* kernel/gui/dirty.h - DAY107: the dirty rectangle list (doc/dirty-rect.md). Recording only; rendering is unchanged. */
#ifndef LUMA_DIRTY_H
#define LUMA_DIRTY_H
#define DIRTY_MAX 16
typedef struct { int x, y, w, h; } rect_t;
void dirty_reset(int screen_w, int screen_h);    /* empty list for the next frame */
void dirty_add(int x, int y, int w, int h);      /* clipped to the screen; empty is ignored */
void dirty_all(void);
int  dirty_is_full(void);
int  dirty_covers(int x, int y);
unsigned dirty_area(void);
int  dirty_count(void);                          /* DAY108: 0 when full */
rect_t dirty_get(int i);
#endif
