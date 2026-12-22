/* The Windows picture, apart from the window itself: the game's frame scaled
 * up by a whole number and centred in a 32-bit buffer the size of the window.
 * The game draws most screens across a grid that fills the window (about
 * 960x540 game pixels at 2x on a 1080p screen, see view_resize) and a few at
 * the PicoCalc's 320x320, which is scaled up further. Kept free of Win32 so
 * the same drawing can be checked on Linux (viewtest.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "../../src/ui.h"
#include "../../src/settings.h"
#include "view.h"

int cw_, ch_;                         /* window size */
uint32_t *bb;                         /* the window's pixels, 0x00RRGGBB */
int need_present;
static int fw_, fh_, fs_, fx, fy;     /* the frame now on show: size, scale, top-left */

/* a new window size: the full grid is the window divided by the pixel scale.
 * Text size picks the scale: Normal is a whole number (crisp); the others
 * are fractional, drawn at the next whole scale and shrunk smoothly to the
 * window when it is shown (see blit in main.c). */
int ww_, wh_;                         /* the window; cw_ x ch_ is the buffer drawn into */
int view_px;                          /* screen pixels per game pixel at Normal; 0 = pick from the window's height */
static int applied_size = -1;
void view_resize(int w, int h) {
    static const float F[5] = { 0.6f, 0.8f, 1.0f, 1.25f, 1.6f };
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    ww_ = w; wh_ = h;
    int ts = CFG.text_size >= 0 && CFG.text_size <= 4 ? CFG.text_size : 2;
    applied_size = ts;
    /* Normal: about 45 text rows: 2x at 1080p, 3x at 1440p and 4K-ish, 1x
     * below 720p, and never a grid past 1280x800 (a bigger pixel then) */
    int px = view_px > 0 ? view_px : h / 500; if (px < 1) px = 1;
    while (px > 1 && (w / px < 320 || h / px < 320)) px--;
    while (w / px > 1280 || h / px > 800) px++;
    float s = px * F[ts];
    if (w / s > SCR_MAX_W) s = (float)w / SCR_MAX_W;
    if (h / s > SCR_MAX_H) s = (float)h / SCR_MAX_H;
    if (w / s < 320 || h / s < 320) s = (w < h ? w : h) / 320.0f;
    if (s < 1) s = 1;
    int k = (int)(s + 0.5f), gw, gh;
    if (fabsf(s - k) < 0.02f) { gw = w / k; gh = h / k; cw_ = w; ch_ = h; }
    else {
        k = (int)ceilf(s);
        gw = (int)(w / s); gh = (int)(h / s);
        if (gw > SCR_MAX_W) gw = SCR_MAX_W;
        if (gh > SCR_MAX_H) gh = SCR_MAX_H;
        cw_ = gw * k; ch_ = gh * k;
    }
    free(bb); bb = calloc((size_t)cw_ * ch_, 4);
    gfx_set_size(gw, gh);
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
    if (ww_ > 0 && wh_ > 0) { wx = (int)((long long)wx * cw_ / ww_); wy = (int)((long long)wy * ch_ / wh_); }
    int gx = (wx - fx) / fs_, gy = (wy - fy) / fs_;
    if (wx < fx || wy < fy || gx >= fw_ || gy >= fh_) return 0;
    *x = gx; *y = gy; return 1;
}
float view_scale(void) { return fs_ > 0 && cw_ > 0 ? (float)fs_ * ww_ / cw_ : 1; }   /* window pixels per game pixel, now */
void view_redraw(void) { fw_ = 0; gfx_invalidate(); }
void view_frame(void) {
    /* the text size setting changed: lay out again */
    if (applied_size >= 0 && CFG.text_size != applied_size && ww_ > 0) { view_resize(ww_, wh_); view_redraw(); }
}
void plat_palette_changed(void) { fw_ = 0; gfx_invalidate(); }
