/* PicoMarket in the browser: the Windows build's picture (view.c) drawn on a
 * canvas, built to WebAssembly with Emscripten.
 *   the page fills the browser tab; F11 or Alt+Enter goes full screen
 *   saves live in the browser (IndexedDB) and stay between visits
 *   the Files button on the page downloads saves, charts and the journal */
#include <emscripten.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dirent.h>
#include <sys/stat.h>
#include "../../src/ui.h"
#include "../../src/settings.h"
#include "../windows/view.h"
#define WEB_BUILD "1"
#define ROOT "/PicoMarket"

/* ---------- time ---------- */
uint32_t plat_ms(void) { return (uint32_t)emscripten_get_now(); }

/* ---------- the canvas ---------- */
static uint8_t *rgba;
static int rgba_n;
EM_JS(void, js_blit, (const uint8_t *p, int w, int h), {
    const c = Module.canvas; if (!c) return;
    if (!Module.ctx2d) Module.ctx2d = c.getContext('2d', { alpha: false });
    const img = new ImageData(new Uint8ClampedArray(HEAPU8.buffer, p, w * h * 4), w, h);
    Module.ctx2d.putImageData(img, 0, 0);
});
static void present(void) {
    if (!bb) return;
    need_present = 0;
    static int sw, sh;
    if (sw != cw_ || sh != ch_) { sw = cw_; sh = ch_; emscripten_set_canvas_element_size("#canvas", cw_, ch_); }
    int n = cw_ * ch_;
    if (n > rgba_n) { free(rgba); rgba = malloc((size_t)n * 4); rgba_n = n; }
    for (int i = 0; i < n; i++) {
        uint32_t v = bb[i]; uint8_t *o = rgba + i * 4;
        o[0] = (uint8_t)(v >> 16); o[1] = (uint8_t)(v >> 8); o[2] = (uint8_t)v; o[3] = 255;
    }
    js_blit(rgba, cw_, ch_);
}
void plat_lcd_done(void) { view_frame(); if (need_present) present(); }

static double css_w, css_h;            /* the canvas on the page, in CSS pixels */
static void layout(void) {
    emscripten_get_element_css_size("#canvas", &css_w, &css_h);
    double dpr = emscripten_get_device_pixel_ratio();
    int w = (int)(css_w * dpr + 0.5), h = (int)(css_h * dpr + 0.5);
    if (w < 320) w = 320;
    if (h < 240) h = 240;
    view_resize(w, h);
    view_redraw(); U.dirty = 1;
}
static EM_BOOL on_resize(int t, const EmscriptenUiEvent *e, void *u) { layout(); return 0; }

/* ---------- the keyboard ---------- */
static int kq[64], kh, kt;
static void kpush(int k) { int n = (kt + 1) % 64; if (n != kh) { kq[kt] = k; kt = n; } }
int plat_key(void) {
    if (kh == kt) return -1;
    int k = kq[kh]; kh = (kh + 1) % 64; return k;
}
EM_JS(void, js_audio_wake, (void), { if (Module.actx && Module.actx.state !== 'running') Module.actx.resume(); });
EM_JS(void, js_fullscreen, (void), {
    if (document.fullscreenElement) document.exitFullscreen(); else document.documentElement.requestFullscreen().catch(() => {});
});
static const struct { const char *name; int k; } KEYS[] = {
    { "ArrowUp", K_UP }, { "ArrowDown", K_DOWN }, { "ArrowLeft", K_LEFT }, { "ArrowRight", K_RIGHT },
    { "Home", K_HOME }, { "End", K_END }, { "PageUp", K_PGUP }, { "PageDown", K_PGDN },
    { "Delete", K_DEL }, { "Escape", K_ESC }, { "Enter", K_ENTER }, { "Backspace", K_BS }, { "Tab", K_TAB },
    { "F1", K_F1 }, { "F2", K_F2 }, { "F3", K_F3 }, { "F4", K_F4 }, { "F5", K_F5 }, { "F6", K_F6 },
    { "F7", K_F7 }, { "F8", K_F8 }, { "F9", K_F9 }, { "F10", K_F10 }, { "F12", K_F12 } };
static EM_BOOL on_key(int t, const EmscriptenKeyboardEvent *e, void *u) {
    js_audio_wake();
    if (e->altKey && !strcmp(e->key, "Enter")) { js_fullscreen(); return 1; }
    if (!strcmp(e->key, "F11")) return 0;                       /* the browser's own full screen */
    if (e->ctrlKey || e->metaKey) return 0;                      /* copy, paste, zoom, tabs: the browser's */
    for (unsigned i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++)
        if (!strcmp(e->key, KEYS[i].name)) { kpush(KEYS[i].k); return 1; }
    unsigned char c = (unsigned char)e->key[0];
    if (c >= 32 && c < 127 && !e->key[1]) { kpush(c); return 1; }
    return 0;
}

/* ---------- the mouse ---------- */
static int mq[32][3], mh, mt;
static void mpush(int m, int x, int y) {
    int last = (mt + 31) % 32;
    if ((m == M_WHEEL_UP || m == M_WHEEL_DOWN) && mh != mt && mq[last][0] == m) return;
    if (m == M_MOVE && mh != mt && mq[last][0] == M_MOVE) { mq[last][1] = x; mq[last][2] = y; return; }
    int n = (mt + 1) % 32; if (n != mh) { mq[mt][0] = m; mq[mt][1] = x; mq[mt][2] = y; mt = n; } }
int plat_mouse(int *x, int *y) {
    if (mh == mt) return -1;
    int *e = mq[mh]; mh = (mh + 1) % 32; *x = e[1]; *y = e[2]; return e[0];
}
static int to_frame(const EmscriptenMouseEvent *e, int *x, int *y) {
    if (css_w <= 0 || css_h <= 0) return 0;
    return view_hit((int)(e->targetX * ww_ / css_w), (int)(e->targetY * wh_ / css_h), x, y);
}
static int dragging;
static EM_BOOL on_mouse(int t, const EmscriptenMouseEvent *e, void *u) {
    int x, y;
    switch (t) {
        case EMSCRIPTEN_EVENT_MOUSEDOWN:
            js_audio_wake();
            if (e->button == 1) return 0;
            if (to_frame(e, &x, &y)) mpush(e->button == 2 ? M_RIGHT : M_LEFT, x, y);
            if (e->button == 0) dragging = 1;
            return 1;
        case EMSCRIPTEN_EVENT_MOUSEUP:
            if (e->button != 0 || !dragging) return 0;
            dragging = 0;
            if (!to_frame(e, &x, &y)) { x = -1; y = -1; }
            mpush(M_LEFT_UP, x, y);
            return 1;
        case EMSCRIPTEN_EVENT_MOUSEMOVE:
            if (to_frame(e, &x, &y)) mpush(M_MOVE, x, y); else mpush(M_LEAVE, 0, 0);
            return 0;
        case EMSCRIPTEN_EVENT_MOUSELEAVE:
            mpush(M_LEAVE, 0, 0); return 0;
    }
    return 0;
}
static double wheel_acc;
static EM_BOOL on_wheel(int t, const EmscriptenWheelEvent *e, void *u) {
    double d = e->deltaY * (e->deltaMode == DOM_DELTA_LINE ? 40 : e->deltaMode == DOM_DELTA_PAGE ? 400 : 1);
    wheel_acc -= d;
    while (wheel_acc >= 100) { wheel_acc -= 100; mpush(M_WHEEL_UP, 0, 0); }
    while (wheel_acc <= -100) { wheel_acc += 100; mpush(M_WHEEL_DOWN, 0, 0); }
    return 1;
}

void plat_idle(void) {}                 /* the browser calls each frame; never sleep */

/* ---------- the rest of the hardware ---------- */
int plat_battery(void) { return -1; }
static int mhz = 300;
int plat_set_cpu_mhz(int m) { mhz = m; return mhz; }
int plat_cpu_mhz(void) { return mhz; }

/* ---------- sound: square-wave notes, one after another, through Web Audio ---------- */
EM_JS(void, js_tone, (int hz, int ms, int vol), {
    if (!Module.actx) { try { Module.actx = new AudioContext(); Module.atime = 0; } catch (e) { return; } }
    const a = Module.actx; if (a.state !== 'running') return;
    const t0 = Math.max(a.currentTime + 0.01, Module.atime), d = ms / 1000;
    Module.atime = t0 + d;
    if (hz <= 0 || vol <= 0) return;
    const o = a.createOscillator(), g = a.createGain();
    o.type = 'square'; o.frequency.value = hz;
    const v = 0.035 * vol, r = Math.min(0.002, d / 3);
    g.gain.setValueAtTime(0, t0); g.gain.linearRampToValueAtTime(v, t0 + r);
    g.gain.setValueAtTime(v, t0 + d - r); g.gain.linearRampToValueAtTime(0, t0 + d);
    o.connect(g).connect(a.destination); o.start(t0); o.stop(t0 + d + 0.01);
});
void plat_tone(int hz, int ms, int vol) {
    if (ms <= 0) return;
    if (vol < 0) vol = 0;
    if (vol > 10) vol = 10;
    js_tone(hz, ms, vol);
}

/* ---------- saves: /PicoMarket, kept in the browser's IndexedDB ---------- */
EM_JS(void, js_sync_soon, (void), {
    if (Module.syncT) return;
    Module.syncT = setTimeout(() => { Module.syncT = 0; FS.syncfs(false, () => { if (Module.onFilesChanged) Module.onFilesChanged(); }); }, 300);
});
static void path(char *b, int n, const char *name) { snprintf(b, n, ROOT "/%s", name); }
int plat_fs_ready(void) { mkdir(ROOT, 0777); mkdir(ROOT "/Challenges", 0777); return 1; }
void plat_fs_rescan(void) {}
int plat_fs_info(char *buf, int len) { snprintf(buf, len, "Saved in this browser"); return 1; }
void *plat_fopen(const char *name, int write) {
    plat_fs_ready();
    char p[300]; path(p, sizeof p, name);
    return fopen(p, write == 2 ? "ab" : write ? "wb" : "rb");
}
int plat_fwrite(void *f, const void *d, int n) { return (int)fwrite(d, 1, (size_t)n, f); }
int plat_fread(void *f, void *d, int n) { return (int)fread(d, 1, (size_t)n, f); }
int plat_fclose(void *f) { int ok = fflush(f) == 0; ok = fclose(f) == 0 && ok; js_sync_soon(); return ok; }
int plat_fremove(const char *name) { char p[300]; path(p, sizeof p, name); int ok = remove(p) == 0; js_sync_soon(); return ok; }
int plat_dir(const char *sub, int (*cb)(const char *name, void *ctx), void *ctx) {
    char p[300]; path(p, sizeof p, sub);
    DIR *d = opendir(p); if (!d) return 0;
    int n = 0; struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char q[600]; struct stat st; snprintf(q, sizeof q, "%s/%s", p, e->d_name);
        if (stat(q, &st) || S_ISDIR(st.st_mode)) continue;
        n++;
        if (cb && !cb(e->d_name, ctx)) break;
    }
    closedir(d);
    return n;
}

/* ---------- start ---------- */
static void frame(void) { ui_frame(); }
static EM_BOOL on_hide(int t, const EmscriptenVisibilityChangeEvent *e, void *u) {
    if (e->hidden && U.have_game) ui_save(0);        /* leaving the tab: autosave */
    return 0;
}
EMSCRIPTEN_KEEPALIVE void web_start(void) {        /* called once the saved files are loaded */
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, 0, 0, on_resize);
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, 0, 0, on_key);
    emscripten_set_mousedown_callback("#canvas", 0, 0, on_mouse);
    emscripten_set_mouseup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, 0, 0, on_mouse);
    emscripten_set_mousemove_callback("#canvas", 0, 0, on_mouse);
    emscripten_set_mouseleave_callback("#canvas", 0, 0, on_mouse);
    emscripten_set_wheel_callback("#canvas", 0, 0, on_wheel);
    emscripten_set_visibilitychange_callback(0, 0, on_hide);
    EM_ASM({ Module.canvas.addEventListener('contextmenu', e => e.preventDefault()); });
    ui_init();                                    /* settings first: the text size picks the layout */
    layout();
    plat_palette_changed();
    gfx_invalidate();
    emscripten_set_main_loop(frame, 0, 0);
}
int main(void) {
    EM_ASM({
        FS.mkdir('/PicoMarket'); FS.mount(IDBFS, {}, '/PicoMarket');
        FS.syncfs(true, () => Module._web_start());
    });
    emscripten_exit_with_live_runtime();
    return 0;
}
