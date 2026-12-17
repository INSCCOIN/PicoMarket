/* The Windows picture, apart from the window itself: the game's frame scaled
 * up by a whole number and centred in a 32-bit buffer the size of the window.
 * The game draws most screens across a grid that fills the window (about
 * 960x540 game pixels at 2x on a 1080p screen, see view_resize) and a few at
 * the PicoCalc's 320x320, which is scaled up further. Kept free of Win32 so
 * the same drawing can be checked on Linux (viewtest.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../../src/ui.h"
#include "view.h"

int cw_, ch_;                         /* window size */
uint32_t *bb;                         /* the window's pixels, 0x00RRGGBB */
int need_present;
static int px = 2;                    /* window pixels per game pixel for the full grid */
static int fw_, fh_, fs_, fx, fy;     /* the frame now on show: size, scale, top-left */

/* a new window size: the full grid is the window divided by the pixel scale */
void view_resize(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w != cw_ || h != ch_ || !bb) {
        free(bb); cw_ = w; ch_ = h;
        bb = calloc((size_t)w * h, 4);
    }
    /* about 45 text rows: 2x at 1080p, 3x at 1440p and 4K-ish, 1x below 720p */
    px = h / 500; if (px < 1) px = 1;
    while (px > 1 && (w / px < 320 || h / px < 320)) px--;
    /* the grid can't be bigger than SCR_MAX: a bigger pixel then, so the game
     * still fills the window (a window 880 high: 2x, not 1x in a box) */
    while (w / px > SCR_MAX_W || h / px > SCR_MAX_H) px++;
    gfx_set_size(w / px, h / px);
    fw_ = 0;                          /* lay the next frame out again */
}

static void frame_layout(void) {
    fw_ = SCR_W; fh_ = SCR_H;
    fs_ = ch_ / fh_; if (cw_ / fw_ < fs_) fs_ = cw_ / fw_;
    if (fs_ < 1) fs_ = 1;
    fx = (cw_ - fw_ * fs_) / 2; fy = (ch_ - fh_ * fs_) / 2;
    if (fx < 0) fx = 0;
    if (fy < 0) fy = 0;
    /* the margins, in the theme's background */
    uint32_t bg = PALETTE[C_BG];
    for (size_t i = 0; i < (size_t)cw_ * ch_; i++) bb[i] = bg;
    need_present = 1;
}

void plat_lcd_row(int y, const uint8_t *row4) {
    if (!bb) return;
    if (SCR_W != fw_ || SCR_H != fh_) frame_layout();
    if (y < 0 || y >= fh_) return;
    for (int sy = 0; sy < fs_; sy++) {
        int py = fy + y * fs_ + sy;
        if (py < 0 || py >= ch_) continue;
        uint32_t *o = bb + (size_t)py * cw_;
        for (int x = 0; x < fw_; x++) {
            uint32_t c = PALETTE[(x & 1) ? (row4[x >> 1] & 15) : (row4[x >> 1] >> 4)];
            int p = fx + x * fs_;
            for (int sx = 0; sx < fs_; sx++, p++) if (p < cw_) o[p] = c;
        }
    }
    need_present = 1;
}
int view_hit(int wx, int wy, int *x, int *y) {
    if (!fw_ || !fs_) return 0;
    int gx = (wx - fx) / fs_, gy = (wy - fy) / fs_;
    if (wx < fx || wy < fy || gx >= fw_ || gy >= fh_) return 0;
    *x = gx; *y = gy; return 1;
}
void view_redraw(void) { fw_ = 0; gfx_invalidate(); }
void view_frame(void) {}
void plat_palette_changed(void) { fw_ = 0; gfx_invalidate(); }
