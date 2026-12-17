/* PicoMarket for Linux: draws to the framebuffer (/dev/fb0), reads the keyboard
 * from the terminal it was started in. Made for 480x320 screens: the game's
 * 320x320 picture sits in the middle with a margin either side; it centres on
 * any other size too.
 *   ./picomarket                  run on /dev/fb0
 *   PICOMARKET_FB=/dev/fb1 ./picomarket
 * Saves go to a PicoMarket/ folder next to the program (PICOMARKET_DIR
 * overrides). Ctrl-Q quits (Ctrl-C too). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <math.h>
#include <dirent.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include "../../src/ui.h"
#include "../../src/font6x12.h"
#include "../../src/settings.h"

/* ---------- time ---------- */
uint32_t plat_ms(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
}
void plat_idle(void) { usleep(4000); }

/* ---------- the screen ---------- */
static int fb_fd = -1, fb_w, fb_h, fb_bpp, fb_stride, off_x, off_y;
static uint8_t *fb;
static size_t fb_len;
static int fb_r, fb_g, fb_b, fb_rl, fb_gl, fb_bl;   /* bit offsets and lengths */

static void side_draw(void);
static uint32_t pack(uint32_t rgb) {
    uint32_t r = rgb >> 16 & 255, g = rgb >> 8 & 255, b = rgb & 255;
    return (r >> (8 - fb_rl)) << fb_r | (g >> (8 - fb_gl)) << fb_g | (b >> (8 - fb_bl)) << fb_b;
}
static void put(uint8_t *p, uint32_t v) {
    if (fb_bpp == 32) memcpy(p, &v, 4);
    else if (fb_bpp == 24) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; }
    else { uint16_t s = (uint16_t)v; memcpy(p, &s, 2); }
}
static void fill_all(uint32_t rgb) {   /* the margins, in the theme's background */
    if (!fb) return;
    uint32_t v = pack(rgb); int bp = fb_bpp / 8;
    for (int y = 0; y < fb_h; y++) for (int x = 0; x < fb_w; x++) put(fb + y * fb_stride + x * bp, v);
}
void plat_lcd_row(int y, const uint8_t *row4) {
    if (!fb || y + off_y < 0 || y + off_y >= fb_h) return;
    uint32_t pal[16]; for (int i = 0; i < 16; i++) pal[i] = pack(PALETTE[i]);
    int bp = fb_bpp / 8;
    uint8_t *line = fb + (size_t)(y + off_y) * fb_stride;
    for (int x = 0; x < SCR_W; x++) {
        int px = x + off_x;
        if (px < 0 || px >= fb_w) continue;
        int c = (x & 1) ? (row4[x >> 1] & 15) : (row4[x >> 1] >> 4);
        put(line + px * bp, pal[c]);
    }
}
void plat_lcd_done(void) { side_draw(); if (fb && fb_fd < 0) msync(fb, fb_len, MS_ASYNC); }
void plat_palette_changed(void) { fill_all(PALETTE[0]); gfx_invalidate(); }

/* ---------- the side panels: what the margins of a wide screen show ---------- */
#define SP_COLS 13
static int side_w;   /* the margin's width in pixels; 0 = no room */
static void sp_char(int px, int py, char ch, int fg) {
    unsigned char u = (unsigned char)ch;
    if (u < 32 || u > 126) u = '?';
    const uint8_t *g = font6x12[u - 32];
    int bp = fb_bpp / 8; uint32_t v = pack(PALETTE[fg]);
    for (int r = 0; r < CH; r++) for (int c = 0; c < CW; c++)
        if (g[r] & (0x80 >> c)) {
            int x = px + c, y = py + r;
            if (x >= 0 && x < fb_w && y >= 0 && y < fb_h) put(fb + (size_t)y * fb_stride + x * bp, v);
        }
}
/* text at (col,row) of a panel whose left edge is x0 */
static void sp_text(int x0, int col, int row, const char *t, int fg) {
    for (int i = 0; t[i] && col + i < SP_COLS; i++) sp_char(x0 + 1 + (col + i) * CW, off_y + TOP + row * CH, t[i], fg);
}
static void sp_band(int x0, int row, int c) {   /* a section title's band */
    int bp = fb_bpp / 8; uint32_t v = pack(PALETTE[c]);
    for (int y = off_y + TOP + row * CH; y < off_y + TOP + (row + 1) * CH && y < fb_h; y++)
        for (int x = x0; x < x0 + side_w - 1; x++) put(fb + (size_t)y * fb_stride + x * bp, v);
}
static void sp_clear(int x0) {
    int bp = fb_bpp / 8; uint32_t v = pack(PALETTE[C_BG]);
    for (int y = 0; y < fb_h; y++) for (int x = x0; x < x0 + side_w && x < fb_w; x++) put(fb + (size_t)y * fb_stride + x * bp, v);
}
static void sp_money(char *o, double v) {
    double a = fabs(v); const char *sg = v < 0 ? "-" : "";
    if (a >= 1e9) sprintf(o, "%s$%.2fB", sg, a / 1e9);
    else if (a >= 1e6) sprintf(o, "%s$%.2fM", sg, a / 1e6);
    else if (a >= 1e3) sprintf(o, "%s$%.1fK", sg, a / 1e3);
    else sprintf(o, "%s$%.0f", sg, a);
}
static int pc(double d) { return d > 0.00005 ? C_UP : d < -0.00005 ? C_DN : C_DIM; }
/* a ticker and a change on one line: "ABCD  +12.3%" */
static void sp_mover(int x0, int row, const Asset *a, double d) {
    char t[16]; snprintf(t, sizeof t, "%-5.5s", a->tk);
    sp_text(x0, 0, row, t, asset_color(a));
    snprintf(t, sizeof t, "%+6.1f%%", d * 100); sp_text(x0, 6, row, t, pc(d));
}

/* the n biggest movers today: down = 1 for fallers; crypto = 1 only coins */
static int top_movers(int *L, int max, int down, int crypto) {
    int n = 0;
    for (int k = 0; k < max; k++) {
        int best = -1; double bv = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->delisted || asset_hidden(a) || a->bond || a->prev_close <= 0) continue;
            if (crypto && !a->crypto) continue;
            int used = 0; for (int j = 0; j < n; j++) used |= L[j] == i;
            if (used) continue;
            double d = a->price / a->prev_close - 1;
            if ((down ? -d : d) > bv) { bv = down ? -d : d; best = i; }
        }
        if (best < 0) break;
        L[n++] = best;
    }
    return n;
}
static double day_chg(const Asset *a) { return a->prev_close > 0 ? a->price / a->prev_close - 1 : 0; }
static void sp_title(int x0, int row, const char *t, int c) { sp_band(x0, row, C_PANEL); sp_text(x0, 0, row, t, c); }
static void sp_pct(int x0, int row, const char *lbl, double v, int c) {
    char b[24]; snprintf(b, sizeof b, "%-6s%6.2f%%", lbl, v * 100); sp_text(x0, 0, row, b, c);
}

static void side_market(int x0) {   /* the index, the day's movers, the economy */
    char b[32];
    sp_band(x0, 0, C_PANEL); sp_text(x0, 0, 0, "MARKET", C_HI);
    if (G.idx_base > 0) {
        double px = 1000.0 * index_value(0) / G.idx_base;
        float prev = G.hist_n ? G.idx_hist[(G.hist_pos - 1 + HIST) % HIST] : 0;
        double d = prev > 0 ? px / prev - 1 : 0;
        snprintf(b, sizeof b, "PX %.0f", px); sp_text(x0, 0, 1, b, C_FG);
        snprintf(b, sizeof b, "%+.2f%%", d * 100); sp_text(x0, 0, 2, b, pc(d));
    }
    int up[6], dn[6], nu = top_movers(up, 6, 0, 0), nd = top_movers(dn, 6, 1, 0);
    sp_band(x0, 4, C_PANEL); sp_text(x0, 0, 4, "UP TODAY", C_UP);
    for (int k = 0; k < nu; k++) sp_mover(x0, 5 + k, &G.a[up[k]], G.a[up[k]].price / G.a[up[k]].prev_close - 1);
    if (!nu) sp_text(x0, 0, 5, "none", C_DARK);
    sp_band(x0, 12, C_PANEL); sp_text(x0, 0, 12, "DOWN TODAY", C_DN);
    for (int k = 0; k < nd; k++) sp_mover(x0, 13 + k, &G.a[dn[k]], G.a[dn[k]].price / G.a[dn[k]].prev_close - 1);
    if (!nd) sp_text(x0, 0, 13, "none", C_DARK);
    /* the cycle and rates */
    sp_band(x0, 20, C_PANEL); sp_text(x0, 0, 20, "ECONOMY", C_HI);
    static const char *PH[] = { "expansion", "peak", "contraction", "trough", "recovery" };
    if (G.m.phase < 5) sp_text(x0, 0, 21, PH[G.m.phase], C_FG);
    snprintf(b, sizeof b, "rate %.2f%%", G.m.rate * 100); sp_text(x0, 0, 22, b, C_DIM);
    snprintf(b, sizeof b, "10y  %.2f%%", G.m.y10 * 100); sp_text(x0, 0, 23, b, C_DIM);
}

static void side_you(int x0) {   /* your money, holdings and bank */
    char b[32], m[24];
    const Account *me = &G.acc[0];
    double eq = equity_of(0), day = eq - me->eq_prev;
    sp_band(x0, 0, C_PANEL); sp_text(x0, 0, 0, "YOU", C_HI);
    sp_money(m, eq); snprintf(b, sizeof b, "%s", m); sp_text(x0, 0, 1, b, C_HI);
    sp_money(m, day); snprintf(b, sizeof b, "%s%s today", day >= 0 ? "+" : "", m); sp_text(x0, 0, 2, b, pc(day));
    sp_money(m, me->cash); snprintf(b, sizeof b, "cash %s", m); sp_text(x0, 0, 3, b, me->cash < 0 ? C_DN : C_FG);
    double tr = G.start_cash > 0 ? eq / G.start_cash - 1 : 0;
    if (tr >= 9.995) snprintf(b, sizeof b, "x%.0f total", tr + 1); else snprintf(b, sizeof b, "%+.1f%% total", tr * 100);
    sp_text(x0, 0, 4, b, pc(tr));
    /* the biggest holdings and how they are doing */
    sp_band(x0, 6, C_PANEL); sp_text(x0, 0, 6, "HOLDINGS", C_HI);
    int used[16], n = 0;
    for (int k = 0; k < 14; k++) {
        int best = -1; double bv = 0;
        for (int i = 0; i < G.nassets; i++) {
            if (!G.ppos[i]) continue;
            int u = 0; for (int j = 0; j < n; j++) u |= used[j] == i;
            if (u) continue;
            double v = fabs((double)G.ppos[i] * G.a[i].price);
            if (v > bv) { bv = v; best = i; }
        }
        if (best < 0) break;
        used[n++] = best;
    }
    for (int k = 0; k < n && k < 14; k++) {
        const Asset *a = &G.a[used[k]];
        float avg = G.pavg[used[k]];
        double pp = avg > 0 ? (a->price / avg - 1) * (G.ppos[used[k]] > 0 ? 1 : -1) : 0;
        sp_mover(x0, 7 + k, a, pp);
    }
    if (!n) { sp_text(x0, 0, 7, "nothing yet", C_DARK); sp_text(x0, 0, 8, "B buys", C_DARK); }
    if (n > 14) sp_text(x0, 0, 21, "...", C_DIM);
    /* the bank */
    double dp = bank_deposits(), dt = bank_debt();
    if (dp > 0 || dt > 0) {
        sp_band(x0, 22, C_PANEL); sp_text(x0, 0, 22, "BANK", C_HI);
        sp_money(m, dp); snprintf(b, sizeof b, "in  %s", m); sp_text(x0, 0, 23, b, C_UP);
        if (dt > 0) { sp_money(m, dt); snprintf(b, sizeof b, "owe %s", m); sp_text(x0, 0, 24, b, C_ORANGE); }
    }
}

static void side_movers(int x0) {
    int up[11], dn[11], nu = top_movers(up, 11, 0, 0), nd = top_movers(dn, 11, 1, 0);
    sp_title(x0, 0, "UP TODAY", C_UP);
    for (int k = 0; k < nu; k++) sp_mover(x0, 1 + k, &G.a[up[k]], day_chg(&G.a[up[k]]));
    if (!nu) sp_text(x0, 0, 1, "none", C_DARK);
    sp_title(x0, 12, "DOWN TODAY", C_DN);
    for (int k = 0; k < nd; k++) sp_mover(x0, 13 + k, &G.a[dn[k]], day_chg(&G.a[dn[k]]));
    if (!nd) sp_text(x0, 0, 13, "none", C_DARK);
}

static void side_holdings(int x0) {
    sp_title(x0, 0, "HOLDINGS", C_HI);
    int used[24], n = 0;
    for (int k = 0; k < 24; k++) {
        int best = -1; double bv = 0;
        for (int i = 0; i < G.nassets; i++) {
            if (!G.ppos[i]) continue;
            int u = 0; for (int j = 0; j < n; j++) u |= used[j] == i;
            if (u) continue;
            double v = fabs((double)G.ppos[i] * G.a[i].price);
            if (v > bv) { bv = v; best = i; }
        }
        if (best < 0) break;
        used[n++] = best;
    }
    for (int k = 0; k < n; k++) {
        const Asset *a = &G.a[used[k]]; float avg = G.pavg[used[k]];
        sp_mover(x0, 1 + k, a, avg > 0 ? (a->price / avg - 1) * (G.ppos[used[k]] > 0 ? 1 : -1) : 0);
    }
    if (!n) { sp_text(x0, 0, 1, "nothing yet", C_DARK); sp_text(x0, 0, 2, "B buys", C_DARK); }
}

static void side_watch(int x0) {   /* the watchlist: price and day change */
    sp_title(x0, 0, "WATCHLIST", C_HI);
    int row = 1;
    for (int k = 0; k < G.nwatch && row < 24; k++) {
        const Asset *a = &G.a[G.watch[k]];
        if (a->delisted) continue;
        char b[16];
        sp_mover(x0, row++, a, day_chg(a));
        snprintf(b, sizeof b, "%12.*f", a->price >= 1000 ? 0 : a->price >= 10 ? 2 : 4, a->price);
        sp_text(x0, 0, row++, b, C_DIM);
    }
    if (row == 1) { sp_text(x0, 0, 1, "empty", C_DARK); sp_text(x0, 0, 2, "W on a stock", C_DARK); sp_text(x0, 0, 3, "adds it", C_DARK); }
}

static void side_crypto(int x0) {
    char b[24];
    sp_title(x0, 0, "CRYPTO", C_CYAN);
    if (G.cidx_base > 0) {
        double px = 1000.0 * index_value(1) / G.cidx_base;
        snprintf(b, sizeof b, "index %.0f", px); sp_text(x0, 0, 1, b, C_FG);
    }
    sp_text(x0, 0, 2, G.m.c_bull ? "bull market" : "bear market", G.m.c_bull ? C_UP : C_DN);
    int row = 4, any = 0;
    sp_title(x0, 3, "COINS TODAY", C_HI);
    for (int i = 0; i < G.nassets && row < 25; i++) {
        const Asset *a = &G.a[i];
        if (!a->crypto || a->delisted || asset_hidden(a)) continue;
        sp_mover(x0, row++, a, day_chg(a)); any = 1;
    }
    if (!any) sp_text(x0, 0, 4, CFG.f_crypto ? "no coins" : "crypto off", C_DARK);
}

static void side_economy(int x0) {
    char b[24];
    static const char *PH[] = { "expansion", "peak", "contraction", "trough", "recovery" };
    sp_title(x0, 0, "ECONOMY", C_HI);
    if (G.m.phase < 5) sp_text(x0, 0, 1, PH[G.m.phase], C_FG);
    snprintf(b, sizeof b, "%d days left", G.m.phase_left); sp_text(x0, 0, 2, b, C_DIM);
    sp_pct(x0, 4, "GDP", G.m.gdp, G.m.gdp >= 0 ? C_UP : C_DN);
    sp_pct(x0, 5, "infl.", G.m.infl, G.m.infl > 0.04f ? C_ORANGE : C_FG);
    sp_pct(x0, 6, "unemp", G.m.unemp, C_FG);
    sp_title(x0, 8, "RATES", C_HI);
    sp_pct(x0, 9, "policy", G.m.rate, C_FG);
    sp_pct(x0, 10, "2y", G.m.y2, C_FG);
    sp_pct(x0, 11, "10y", G.m.y10, C_FG);
    sp_pct(x0, 12, "hy +", G.m.hy, C_DIM);
    if (G.m.inverted) sp_text(x0, 0, 13, "curve inverted", C_DN);
    if (G.m.exp_d) { snprintf(b, sizeof b, "next %+.2f%%", G.m.exp_d * 100); sp_text(x0, 0, 14, b, G.m.exp_d > 0 ? C_ORANGE : C_UP); }
    sp_title(x0, 16, "MOOD", C_HI);
    snprintf(b, sizeof b, "stocks %+.2f", G.m.sentiment); sp_text(x0, 0, 17, b, G.m.sentiment >= 0 ? C_UP : C_DN);
    snprintf(b, sizeof b, "crypto %+.2f", G.m.c_sent); sp_text(x0, 0, 18, b, G.m.c_sent >= 0 ? C_UP : C_DN);
}

static void side_panel(int which, int x0) {
    switch (which) {
        case SP_MARKET: side_market(x0); break;
        case SP_MOVERS: side_movers(x0); break;
        case SP_YOU: side_you(x0); break;
        case SP_HOLDINGS: side_holdings(x0); break;
        case SP_WATCH: side_watch(x0); break;
        case SP_CRYPTO: side_crypto(x0); break;
        case SP_ECONOMY: side_economy(x0); break;
        default: break;
    }
}

static void side_draw(void) {
    static uint32_t next;
    static int last_l = -1, last_r = -1;
    if (!fb || side_w < SP_COLS * CW) return;
    /* a change in Settings shows at once; otherwise twice a second */
    if (CFG.side_left == last_l && CFG.side_right == last_r && (int32_t)(plat_ms() - next) < 0) return;
    last_l = CFG.side_left; last_r = CFG.side_right;
    next = plat_ms() + 500;
    sp_clear(0); sp_clear(off_x + SCR_W);
    if (!U.have_game || (U.screen == SCR_MENU || U.screen == SCR_NEWGAME || U.screen == SCR_SCEN || U.screen == SCR_EDIT)) {
        sp_text(off_x - side_w, 0, 1, "PicoMarket", C_HI);
        sp_text(off_x - side_w, 0, 2, "for Linux", C_DIM);
        return;
    }
    side_panel(CFG.side_left, off_x - side_w);
    side_panel(CFG.side_right, off_x + SCR_W);
    /* thin rules between the panels and the game */
    int bp = fb_bpp / 8; uint32_t v = pack(PALETTE[C_DARK]);
    for (int y = 0; y < fb_h; y++) {
        if (CFG.side_left != SP_OFF) put(fb + (size_t)y * fb_stride + (off_x - 1) * bp, v);
        if (CFG.side_right != SP_OFF) put(fb + (size_t)y * fb_stride + (off_x + SCR_W) * bp, v);
    }
}

static int tty_graphics;
static int fb_open(void) {
    const char *dev = getenv("PICOMARKET_FB"); if (!dev) dev = "/dev/fb0";
    const char *test = getenv("PICOMARKET_FB_FILE");   /* a plain file standing in for a 480x320x32 screen */
    if (test) {
        fb_w = 480; fb_h = 320; fb_bpp = 32; fb_stride = fb_w * 4; fb_len = (size_t)fb_stride * fb_h;
        fb_r = 16; fb_g = 8; fb_b = 0; fb_rl = fb_gl = fb_bl = 8;
        int f = open(test, O_RDWR | O_CREAT, 0644);
        if (f < 0 || ftruncate(f, (off_t)fb_len)) { perror(test); return 0; }
        fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
        close(f);
    } else {
        fb_fd = open(dev, O_RDWR);
        if (fb_fd < 0) { fprintf(stderr, "picomarket: can't open %s: %s\n", dev, strerror(errno)); return 0; }
        struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
        if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) || ioctl(fb_fd, FBIOGET_FSCREENINFO, &f)) { perror("framebuffer info"); return 0; }
        fb_w = (int)v.xres; fb_h = (int)v.yres; fb_bpp = (int)v.bits_per_pixel; fb_stride = (int)f.line_length;
        if (fb_bpp != 16 && fb_bpp != 24 && fb_bpp != 32) { fprintf(stderr, "picomarket: %d-bit framebuffer not supported\n", fb_bpp); return 0; }
        fb_r = v.red.offset; fb_g = v.green.offset; fb_b = v.blue.offset;
        fb_rl = v.red.length; fb_gl = v.green.length; fb_bl = v.blue.length;
        fb_len = (size_t)fb_stride * fb_h;
        fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, (off_t)v.yoffset * fb_stride);
    }
    if (fb == MAP_FAILED) { fb = NULL; perror("mmap"); return 0; }
    off_x = (fb_w - SCR_W) / 2; off_y = (fb_h - SCR_H) / 2;
    if (off_y < 0) off_y = 0;   /* a short screen: the top stays (header first) */
    side_w = off_x;
    plat_side_panels = side_w >= SP_COLS * CW;   /* Settings offers the panels */
    /* the console's text cursor and messages stay off the picture */
    if (!test && ioctl(STDIN_FILENO, KDSETMODE, KD_GRAPHICS) == 0) tty_graphics = 1;
    return 1;
}

/* ---------- the keyboard: the terminal, raw ---------- */
static struct termios tio_old;
static int tio_set;
static void restore(void) {
    if (tio_set) { tcsetattr(STDIN_FILENO, TCSANOW, &tio_old); tio_set = 0; }
    if (tty_graphics) { ioctl(STDIN_FILENO, KDSETMODE, KD_TEXT); tty_graphics = 0; }
    printf("\033[?25h"); fflush(stdout);
}
static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }
static void kbd_open(void) {
    if (tcgetattr(STDIN_FILENO, &tio_old) == 0) {
        struct termios t = tio_old;
        t.c_lflag &= ~(ICANON | ECHO | ISIG);
        t.c_iflag &= ~(IXON | ICRNL | INLCR);
        t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &t); tio_set = 1;
    }
    fcntl(STDIN_FILENO, F_SETFL, fcntl(STDIN_FILENO, F_GETFL) | O_NONBLOCK);
    printf("\033[?25l"); fflush(stdout);
}

static unsigned char ib[64]; static int in_n;
static void fill(void) {
    if (in_n < (int)sizeof ib) { ssize_t r = read(STDIN_FILENO, ib + in_n, sizeof ib - in_n); if (r > 0) in_n += (int)r; }
}
static void eat(int n) { memmove(ib, ib + n, in_n - n); in_n -= n; }
/* escape sequences from xterm-style terminals and the Linux console */
static const struct { const char *s; int k; } SEQ[] = {
    { "[A", K_UP }, { "[B", K_DOWN }, { "[C", K_RIGHT }, { "[D", K_LEFT },
    { "OA", K_UP }, { "OB", K_DOWN }, { "OC", K_RIGHT }, { "OD", K_LEFT },
    { "[H", K_HOME }, { "[F", K_END }, { "OH", K_HOME }, { "OF", K_END },
    { "[1~", K_HOME }, { "[4~", K_END }, { "[3~", K_DEL }, { "[5~", K_PGUP }, { "[6~", K_PGDN },
    { "OP", K_F1 }, { "OQ", K_F2 }, { "OR", K_F3 }, { "OS", K_F4 },
    { "[[A", K_F1 }, { "[[B", K_F2 }, { "[[C", K_F3 }, { "[[D", K_F4 }, { "[[E", K_F5 },
    { "[11~", K_F1 }, { "[12~", K_F2 }, { "[13~", K_F3 }, { "[14~", K_F4 }, { "[15~", K_F5 },
    { "[17~", K_F6 }, { "[18~", K_F7 }, { "[19~", K_F8 }, { "[20~", K_F9 }, { "[21~", K_F10 },
};
int plat_key(void) {
    fill();
    if (!in_n) return -1;
    int c = ib[0];
    if (c == 27) {
        if (in_n == 1) { usleep(15000); fill(); }   /* a lone Esc, or the start of a sequence */
        if (in_n == 1) { eat(1); return K_ESC; }
        for (unsigned i = 0; i < sizeof SEQ / sizeof *SEQ; i++) {
            int l = (int)strlen(SEQ[i].s);
            if (in_n >= 1 + l && !memcmp(ib + 1, SEQ[i].s, l)) { eat(1 + l); return SEQ[i].k; }
        }
        /* unknown: drop the sequence up to its last letter or ~ */
        int n = 1; while (n < in_n && n < 8) { int ch = ib[n++]; if (n > 2 && ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '~')) break; }
        eat(n); return -1;
    }
    eat(1);
    if (c == 17 || c == 3) { quit = 1; return -1; }   /* Ctrl-Q, Ctrl-C */
    if (c == '\r' || c == '\n') return K_ENTER;
    if (c == 127 || c == 8) return K_BS;
    return c;
}

/* ---------- the rest of the hardware ---------- */
int plat_battery(void) {
    DIR *d = opendir("/sys/class/power_supply");
    if (!d) return -1;
    struct dirent *e; int pct = -1;
    while ((e = readdir(d)) && pct < 0) {
        if (e->d_name[0] == '.') continue;
        char p[300]; snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
        FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &pct) != 1) pct = -1; fclose(f); }
    }
    closedir(d);
    return pct;
}
static int mhz = 300;
int plat_set_cpu_mhz(int m) { mhz = m; return mhz; }   /* the OS runs the clock */
int plat_cpu_mhz(void) { return mhz; }
void plat_tone(int hz, int ms, int vol) { (void)hz; (void)ms; (void)vol; }

/* ---------- saves: a PicoMarket folder next to the program ---------- */
static char root[512];
static void set_root(void) {
    const char *e = getenv("PICOMARKET_DIR");
    if (e) { snprintf(root, sizeof root, "%s", e); return; }
    char exe[400]; ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) { snprintf(root, sizeof root, "PicoMarket"); return; }
    exe[n] = 0; char *s = strrchr(exe, '/'); if (s) *s = 0;
    snprintf(root, sizeof root, "%s/PicoMarket", exe);
}
static void path(char *b, const char *name) { snprintf(b, 640, "%s/%s", root, name); }
int plat_fs_ready(void) {
    char p[640];
    mkdir(root, 0755); path(p, "Challenges"); mkdir(p, 0755);
    struct stat st; return stat(root, &st) == 0 && S_ISDIR(st.st_mode);
}
void plat_fs_rescan(void) {}
int plat_fs_info(char *buf, int len) {
    int ok = plat_fs_ready();
    snprintf(buf, len, ok ? "Folder %.40s" : "Can't use %.36s", root);
    return ok;
}
void *plat_fopen(const char *name, int write) {
    if (!plat_fs_ready()) return NULL;
    char p[640]; path(p, name);
    return fopen(p, write == 2 ? "ab" : write ? "wb" : "rb");
}
int plat_fwrite(void *f, const void *d, int n) { return (int)fwrite(d, 1, (size_t)n, f); }
int plat_fread(void *f, void *d, int n) { return (int)fread(d, 1, (size_t)n, f); }
int plat_fclose(void *f) { int ok = fflush(f) == 0 && fsync(fileno(f)) == 0; return fclose(f) == 0 && ok; }
int plat_fremove(const char *name) { char p[640]; path(p, name); return remove(p) == 0; }
int plat_dir(const char *sub, int (*cb)(const char *name, void *ctx), void *ctx) {
    if (!plat_fs_ready()) return 0;
    char p[640]; path(p, sub);
    DIR *d = opendir(p); if (!d) return 0;
    struct dirent *e; int n = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        n++;
        if (cb && !cb(e->d_name, ctx)) break;
    }
    closedir(d);
    return n;
}

int main(int argc, char **argv) {
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        printf("PicoMarket for Linux: run it from a console with a framebuffer.\n"
               "  PICOMARKET_FB=/dev/fbN   framebuffer to use (default /dev/fb0)\n"
               "  PICOMARKET_DIR=path      folder for saves (default: PicoMarket/ next to the program)\n"
               "Ctrl-Q or Ctrl-C quits. Your user needs access to the framebuffer (the video group).\n");
        return 0;
    }
    set_root();
    if (!fb_open()) return 1;
    kbd_open();
    atexit(restore);
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig);
    plat_palette_changed();
    ui_init();
    gfx_invalidate();
    const char *frames = getenv("PICOMARKET_FRAMES");   /* tests: stop after N frames */
    long left = frames ? atol(frames) : -1;
    while (!quit && left-- != 0) ui_frame();
    if (U.have_game && plat_fs_ready()) ui_save(0);   /* autosave on the way out */
    if (fb_fd >= 0) fill_all(0);   /* leave the console clean */
    return 0;
}
