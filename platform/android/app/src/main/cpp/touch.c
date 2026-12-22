#include <math.h>
#include <stdlib.h>
#include "../../../../../../src/ui.h"
#include "../../../../../windows/view.h"
#include "touch.h"

static float dp = 3;
void touch_setup(float density) { dp = density > 0.5f ? density : 1; }

/* the queue plat_mouse hands to the game */
static int mq[32][3], mh, mt;
static void mpush(int m, int x, int y) {
    int n = (mt + 1) % 32;
    if (n != mh) { mq[mt][0] = m; mq[mt][1] = x; mq[mt][2] = y; mt = n; }
}
int plat_mouse(int *x, int *y) {
    if (mh == mt) return -1;
    int *e = mq[mh]; mh = (mh + 1) % 32; *x = e[1]; *y = e[2]; return e[0];
}

int touch_pending(void) { return mh != mt; }

enum { M_NONE, M_WAIT, M_SCROLL, M_CHART, M_PINCHING };
static int mode;
static float sx0, sy0, ly, acc;             /* where it began, the last y, rows not yet sent */
static float vel; static uint32_t lt;     /* rows a second, for the fling */
static int fling; static uint32_t ft;
static float span0;
static float tap_x = -1e6f, tap_y; static uint32_t tap_t;   /* the last tap, for double taps */

static float row_px(void) { return CH * view_scale(); }
static void pan(float rows) {
    acc += rows;
    int n = (int)acc;
    if (n) { acc -= n; ui_touch_pan(n); }
}

static void tap(float x, float y, uint32_t ms) {
    /* a second tap close by is meant for the same place: that opens the row
     * even when the finger landed a row off */
    if (ms - tap_t < 450 && hypotf(x - tap_x, y - tap_y) < 28 * dp) { x = tap_x; y = tap_y; tap_x = -1e6f; }
    else { tap_x = x; tap_y = y; }
    tap_t = ms;
    int gx, gy;
    if (!view_hit((int)x, (int)y, &gx, &gy)) return;
    ui_touch_snap(&gx, &gy, (int)(14 * dp / view_scale()));
    if (ui_touch_chart(gx, gy)) { mpush(M_MOVE, gx, gy); return; }   /* the day under the finger stays marked */
    mpush(M_LEFT, gx, gy);
    mpush(M_LEFT_UP, gx, gy);
}

void touch_event(int act, float x, float y, float span, uint32_t ms) {
    int gx, gy;
    switch (act) {
        case T_DOWN:
            mode = fling ? M_SCROLL : M_WAIT;       /* a touch stops a fling, and is not a tap then */
            fling = 0; sx0 = x; sy0 = ly = y; acc = 0; vel = 0; lt = ms;
            mpush(M_LEAVE, 0, 0);
            return;
        case T_MOVE:
            if (mode == M_WAIT) {
                if (hypotf(x - sx0, y - sy0) < 9 * dp) return;
                mode = view_hit((int)sx0, (int)sy0, &gx, &gy) && ui_touch_chart(gx, gy) ? M_CHART : M_SCROLL;
                ly = y;
            }
            if (mode == M_CHART) { if (view_hit((int)x, (int)y, &gx, &gy)) mpush(M_MOVE, gx, gy); return; }
            if (mode == M_SCROLL) {
                float d = (ly - y) / row_px(); ly = y;
                uint32_t dt = ms - lt; lt = ms;
                if (dt > 0) vel = vel * 0.6f + d * 1000 / dt * 0.4f;
                pan(d);
            }
            return;
        case T_UP:
            if (mode == M_WAIT) tap(sx0, sy0, ms);
            else if (mode == M_SCROLL && ms - lt < 60 && fabsf(vel) > 12) {
                if (vel > 250) vel = 250;
                if (vel < -250) vel = -250;
                fling = 1; ft = ms;
            }
            mode = M_NONE; return;
        case T_CANCEL: mode = M_NONE; fling = 0; return;
        case T_PINCH:
            if (mode != M_PINCHING) { mode = M_PINCHING; span0 = span; fling = 0; return; }
            if (span0 < 1 || !view_hit((int)x, (int)y, &gx, &gy) || !ui_touch_chart(gx, gy)) { span0 = span; return; }
            if (span > span0 * 1.12f || span < span0 / 1.12f) {
                mpush(M_MOVE, gx, gy);
                mpush(span > span0 ? M_WHEEL_UP : M_WHEEL_DOWN, gx, gy);
                span0 = span;
            }
            return;
    }
}

int touch_frame(uint32_t ms) {
    if (!fling) return 0;
    float dt = (ms - ft) / 1000.0f; ft = ms;
    if (dt > 0.1f) dt = 0.1f;
    pan(vel * dt);
    vel *= expf(-dt * 3.2f);
    if (fabsf(vel) < 3) fling = 0;
    return fling;
}
