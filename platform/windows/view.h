/* the picture for the Windows build (view.c) */
#include <stdint.h>
extern uint32_t *bb;              /* cw_ x ch_ pixels, 0x00RRGGBB */
extern int cw_, ch_, need_present;
extern int ww_, wh_;              /* the window; bb is stretched to it */
extern int view_px;               /* phones: pixels per game pixel, from the display's density; 0 = automatic */
void view_resize(int w, int h);   /* a new window size: lay out again */
void view_frame(void);            /* after a game frame: redraw the panels when due */
int  view_hit(int wx, int wy, int *x, int *y);   /* window pixel -> frame pixel; 0 outside */
void view_redraw(void);           /* everything again, now (after a resize) */
float view_scale(void);
