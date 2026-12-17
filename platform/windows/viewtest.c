/* Checks the Windows picture on Linux: the same view.c, without a window.
 *   make viewtest && ./viewtest out.ppm [WIDTH HEIGHT [SCREENKEYS]]
 * starts a game, plays a few months, gives you some holdings and a watchlist,
 * presses SCREENKEYS (e.g. "2" for a stock) and writes the window as a PPM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "../../src/ui.h"
#include "view.h"

uint32_t plat_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000u); }
static const char *keys;
int plat_mouse(int *x, int *y) { (void)x; (void)y; return -1; }
int plat_key(void) { return keys && *keys ? (*keys == '~' ? (keys++, K_ENTER) : *keys++) : -1; }
void plat_idle(void) {}
void plat_lcd_done(void) { view_frame(); }
int plat_battery(void) { return -1; }
int plat_set_cpu_mhz(int m) { return m; }
int plat_cpu_mhz(void) { return 300; }
void plat_tone(int hz, int ms, int vol) { (void)hz; (void)ms; (void)vol; }
static char root[256];
int plat_fs_ready(void) { mkdir(root, 0755); return 1; }
void plat_fs_rescan(void) {}
int plat_fs_info(char *b, int n) { snprintf(b, n, "%s", root); return 1; }
void *plat_fopen(const char *name, int w) { char p[600]; snprintf(p, sizeof p, "%s/%s", root, name); return fopen(p, w == 2 ? "ab" : w ? "wb" : "rb"); }
int plat_fwrite(void *f, const void *d, int n) { return (int)fwrite(d, 1, n, f); }
int plat_fread(void *f, void *d, int n) { return (int)fread(d, 1, n, f); }
int plat_fclose(void *f) { return fclose(f) == 0; }
int plat_fremove(const char *name) { char p[600]; snprintf(p, sizeof p, "%s/%s", root, name); return remove(p) == 0; }
int plat_dir(const char *sub, int (*cb)(const char *, void *), void *ctx) { (void)sub; (void)cb; (void)ctx; return 0; }

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    int w = argc > 3 ? atoi(argv[2]) : 1920, h = argc > 3 ? atoi(argv[3]) : 1080;
    snprintf(root, sizeof root, "/tmp/pm_viewtest_%d", (int)getpid());
    view_resize(w, h);
    ui_init();
    if (getenv("TS")) { CFG.text_size = atoi(getenv("TS")); view_resize(w, h); }
    if (argc > 4 && !strcmp(argv[4], "menu")) { for (int i = 0; i < 5; i++) ui_frame(); }
    else {
        NewGameOpts o; memset(&o, 0, sizeof o);
        o.seed = 7; o.nstocks = 200; o.ncoins = 40; o.nbrokers = 60; o.cash = 100000;
        world_new(&o); U.have_game = 1; U.screen = SCR_MARKET;
        for (int i = 0; i < 90 * HOURS_PER_DAY; i++) sim_tick();
        for (int i = 0; i < 9; i++) { int a = i * 7 % G.nassets; G.ppos[a] = 10 + i * 13; G.pavg[a] = G.a[a].price * (0.9f + 0.03f * i); }
        G.nwatch = 0; for (int i = 0; i < 6; i++) G.watch[G.nwatch++] = (uint16_t)(i * 5 + 3);
        keys = argc > 4 ? argv[4] : NULL;
        for (int i = 0; i < 30; i++) { U.dirty = 1; ui_frame(); }
    }
    if (getenv("RESIZE")) { int a, b; sscanf(getenv("RESIZE"), "%dx%d", &a, &b); view_resize(a, b); view_redraw(); gfx_invalidate(); }
    plat_palette_changed(); U.dirty = 1; ui_frame(); view_frame();
    /* the window as Windows shows it: the buffer averaged down to the window (HALFTONE) */
    FILE *f = fopen(argv[1], "wb");
    fprintf(f, "P6\n%d %d\n255\n", ww_, wh_);
    for (int y = 0; y < wh_; y++) for (int x = 0; x < ww_; x++) {
        int x0 = (int)((long long)x * cw_ / ww_), x1 = (int)((long long)(x + 1) * cw_ / ww_);
        int y0 = (int)((long long)y * ch_ / wh_), y1 = (int)((long long)(y + 1) * ch_ / wh_);
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        unsigned r = 0, g = 0, b = 0, n = 0;
        for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) { uint32_t c = bb[(size_t)yy * cw_ + xx]; r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255; n++; }
        fputc(r / n, f); fputc(g / n, f); fputc(b / n, f);
    }
    fclose(f);
    return 0;
}
