/* The Windows picture, apart from the window itself: the game scaled up in the
 * middle and the live panels either side, drawn into a 32-bit buffer.
 * Kept free of Win32 so the same drawing can be checked on Linux
 * (viewtest.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "../../src/ui.h"
#include "../../src/font6x12.h"
#include "../../src/settings.h"
#include "view.h"

/* ---------- the picture ---------- */
int cw_, ch_;                 /* client size */
uint32_t *bb;                 /* client-sized back buffer, 0x00RRGGBB */
static uint8_t gpix[SCR_W * SCR_H];  /* the game picture, palette indices */
static int scale = 1, gx, gy;        /* game picture: scale and top-left */
int dirty_all = 1, need_present;
static uint32_t panels_next;

static void panels_draw(void);

void plat_lcd_row(int y, const uint8_t *row4) {
    if (y < 0 || y >= SCR_H) return;
    uint8_t *d = gpix + y * SCR_W;
    for (int x = 0; x < SCR_W; x++) d[x] = (x & 1) ? (row4[x >> 1] & 15) : (row4[x >> 1] >> 4);
    if (!bb) return;
    /* scale the row straight into the back buffer */
    for (int sy = 0; sy < scale; sy++) {
        int py = gy + y * scale + sy;
        if (py < 0 || py >= ch_) continue;
        uint32_t *o = bb + (size_t)py * cw_;
        for (int x = 0; x < SCR_W; x++) {
            uint32_t c = PALETTE[d[x]];
            int px = gx + x * scale;
            for (int sx = 0; sx < scale; sx++, px++) if (px >= 0 && px < cw_) o[px] = c;
        }
    }
    need_present = 1;
}
void view_redraw(void) { dirty_all = 1; panels_draw(); }
void view_frame(void) {
    if ((int32_t)(plat_ms() - panels_next) >= 0 || dirty_all) panels_draw();
}
void plat_palette_changed(void) { dirty_all = 1; gfx_invalidate(); }

/* ---------- drawing for the panels ---------- */
static int fs = 1;                    /* panel font scale */
static int fw, fh;                    /* panel cell size in pixels */
static void px_fill(int x, int y, int w, int h, uint32_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > cw_) w = cw_ - x;
    if (y + h > ch_) h = ch_ - y;
    for (int j = 0; j < h; j++) { uint32_t *o = bb + (size_t)(y + j) * cw_ + x; for (int i = 0; i < w; i++) o[i] = c; }
}
static void px_char(int x, int y, char ch, uint32_t c, int s) {
    unsigned char u = (unsigned char)ch;
    if (u < 32 || u > 126) u = '?';
    const uint8_t *g = font6x12[u - 32];
    for (int r = 0; r < CH; r++) for (int k = 0; k < CW; k++)
        if (g[r] & (0x80 >> k)) px_fill(x + k * s, y + r * s, s, s, c);
}
static void px_line(int x0, int y0, int x1, int y1, uint32_t c, int th) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        px_fill(x0, y0, th, th, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

/* a panel: a column of text cells at pixel x0, ncol cells wide */
typedef struct { int x0, y0, ncol, nrow; } Pane;
static void T(const Pane *p, int col, int row, const char *t, int fg) {
    if (row < 0 || row >= p->nrow) return;
    for (int i = 0; t[i] && col + i < p->ncol; i++)
        if (t[i] != ' ') px_char(p->x0 + (col + i) * fw, p->y0 + row * fh, t[i], PALETTE[fg], fs);
}
static void TR(const Pane *p, int endcol, int row, const char *t, int fg) {   /* right-aligned */
    int n = (int)strlen(t); T(p, endcol - n, row, t, fg);
}
static void band(const Pane *p, int row, const char *t, int fg) {
    if (row < 0 || row >= p->nrow) return;
    px_fill(p->x0 - fs * 2, p->y0 + row * fh, p->ncol * fw + fs * 4, fh, PALETTE[C_PANEL]);
    T(p, 0, row, t, fg);
}
static void money(char *o, double v) {
    double a = fabs(v); const char *sg = v < 0 ? "-" : "";
    if (a >= 1e9) sprintf(o, "%s$%.2fB", sg, a / 1e9);
    else if (a >= 1e6) sprintf(o, "%s$%.2fM", sg, a / 1e6);
    else if (a >= 1e4) sprintf(o, "%s$%.1fK", sg, a / 1e3);
    else sprintf(o, "%s$%.2f", sg, a);
}
static void price_txt(char *o, double p) { sprintf(o, "%.*f", p >= 1000 ? 2 : p >= 10 ? 2 : 4, p); }
static int pc(double d) { return d > 0.00005 ? C_UP : d < -0.00005 ? C_DN : C_DIM; }
static double day_chg(const Asset *a) { return a->prev_close > 0 ? a->price / a->prev_close - 1 : 0; }

static int top_movers(int *L, int max, int down) {
    int n = 0;
    for (int k = 0; k < max; k++) {
        int best = -1; double bv = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->delisted || asset_hidden(a) || a->bond || a->prev_close <= 0) continue;
            int used = 0; for (int j = 0; j < n; j++) used |= L[j] == i;
            if (used) continue;
            double d = day_chg(a);
            if ((down ? -d : d) > bv) { bv = down ? -d : d; best = i; }
        }
        if (best < 0) break;
        L[n++] = best;
    }
    return n;
}

/* a line chart of a history ring in rows r0..r0+nr-1 */
static void ring_chart(const Pane *p, int r0, int nr, const float *f, const double *d, int days, int col) {
    int n = G.hist_n < days ? G.hist_n : days;
    if (n < 2) return;
    float v[HIST]; float lo = 1e30f, hi = -1e30f;
    for (int k = 0; k < n; k++) {
        int i = (G.hist_pos - n + k + HIST * 2) % HIST;
        v[k] = f ? f[i] : (float)d[i];
        if (v[k] < lo) lo = v[k];
        if (v[k] > hi) hi = v[k];
    }
    if (hi <= lo) hi = lo + 1;
    int x = p->x0, y = p->y0 + r0 * fh + fs * 2, w = p->ncol * fw, h = nr * fh - fs * 4;
    for (int g = 1; g < 4; g++) px_fill(x, y + h * g / 4, w, 1, PALETTE[C_DARK]);
    int px0 = 0, py0 = 0;
    for (int k = 0; k < n; k++) {
        int px = x + (int)((long)k * (w - 1) / (n - 1));
        int py = y + h - 1 - (int)((v[k] - lo) / (hi - lo) * (h - 1));
        if (k) px_line(px0, py0, px, py, PALETTE[col], fs);
        px0 = px; py0 = py;
    }
}

/* ---------- the left side: you ---------- */
static void side_left(const Pane *p) {
    char b[64], m[32], m2[32];
    const Account *me = &G.acc[0];
    double eq = equity_of(0), day = eq - me->eq_prev;
    int r = 0;
    band(p, r++, "YOUR ACCOUNT", C_HI);
    money(m, eq); snprintf(b, sizeof b, "Net worth  %s", m); T(p, 0, r++, b, C_HI);
    money(m, day); snprintf(b, sizeof b, "Today      %s%s", day >= 0 ? "+" : "", m); T(p, 0, r++, b, pc(day));
    double tr = G.start_cash > 0 ? eq / G.start_cash - 1 : 0;
    if (tr >= 9.995) snprintf(b, sizeof b, "Total      x%.1f", tr + 1); else snprintf(b, sizeof b, "Total      %+.2f%%", tr * 100);
    T(p, 0, r++, b, pc(tr));
    money(m, me->cash); snprintf(b, sizeof b, "Cash       %s", m); T(p, 0, r++, b, me->cash < 0 ? C_DN : C_FG);
    double dp = bank_deposits(), dt = bank_debt();
    if (dp > 0 || dt > 0) {
        money(m, dp); money(m2, dt);
        snprintf(b, sizeof b, "Bank       %s", m); T(p, 0, r++, b, C_UP);
        if (dt > 0) { snprintf(b, sizeof b, "Owed       %s", m2); T(p, 0, r++, b, C_ORANGE); }
    }
    r++;
    /* holdings, biggest first */
    int nh_max = (p->nrow - r) / 2 - 2;
    if (nh_max < 3) nh_max = 3;
    band(p, r++, "HOLDINGS", C_HI);
    T(p, 0, r, "TICK", C_DIM); TR(p, p->ncol - 18, r, "QTY", C_DIM); TR(p, p->ncol - 8, r, "VALUE", C_DIM); TR(p, p->ncol, r, "P&L", C_DIM); r++;
    static int used[64]; int n = 0, total = 0;
    for (int i = 0; i < G.nassets; i++) if (G.ppos[i]) total++;
    for (int k = 0; k < nh_max && k < 64; k++) {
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
        int i = used[k]; const Asset *a = &G.a[i];
        double q = G.ppos[i], v = q * a->price; float avg = G.pavg[i];
        double pp = avg > 0 ? (a->price / avg - 1) * (q > 0 ? 1 : -1) : 0;
        T(p, 0, r, a->tk, asset_color(a));
        if (fabs(q) >= 1e6) snprintf(b, sizeof b, "%.2fM", q / 1e6);
        else if (fabs(q) >= 100 || q == floor(q)) snprintf(b, sizeof b, "%.0f", q);
        else snprintf(b, sizeof b, "%.3f", q);
        TR(p, p->ncol - 18, r, b, q < 0 ? C_ORANGE : C_FG);
        money(m, v); TR(p, p->ncol - 8, r, m, C_FG);
        snprintf(b, sizeof b, "%+.1f%%", pp * 100); TR(p, p->ncol, r, b, pc(pp));
        r++;
    }
    if (!n) { T(p, 0, r++, "Nothing yet. Pick a stock and", C_DARK); T(p, 0, r++, "press B to buy.", C_DARK); }
    else if (total > n) { snprintf(b, sizeof b, "+ %d more (2 Me shows them all)", total - n); T(p, 0, r++, b, C_DIM); }
    r++;
    /* the news, newest first, wrapped */
    band(p, r++, "NEWS", C_HI);
    for (int k = 0; k < G.news_n && r < p->nrow; k++) {
        const News *nw = &G.news[(G.news_head - 1 - k + MAX_NEWS * 2) % MAX_NEWS];
        if (!CFG.f_crypto && nw->asset < G.nassets && G.a[nw->asset].crypto) continue;
        int col = nw->tone > 0 ? C_UP : nw->tone < 0 ? C_DN : C_FG;
        const char *t = nw->text; int len = (int)strlen(t), w = p->ncol - 2, first = 1;
        while (len > 0 && r < p->nrow) {
            int cut = len;
            if (cut > w) { cut = w; while (cut > 0 && t[cut] != ' ') cut--; if (cut <= 0) cut = w; }
            char line[80]; snprintf(line, sizeof line, "%.*s", cut, t);
            T(p, first ? 0 : 2, r++, line, first ? col : C_DIM);
            if (first) { first = 0; w = p->ncol - 2; }
            t += cut; len -= cut; while (*t == ' ') { t++; len--; }
        }
    }
}

/* ---------- the right side: the market ---------- */
static void side_right(const Pane *p) {
    char b[64];
    int r = 0, half = p->ncol / 2;
    band(p, r++, "MARKET", C_HI);
    if (G.idx_base > 0) {
        double px = 1000.0 * index_value(0) / G.idx_base;
        float prev = G.hist_n ? G.idx_hist[(G.hist_pos - 1 + HIST) % HIST] : 0;
        double d = prev > 0 ? px / prev - 1 : 0;
        snprintf(b, sizeof b, "PX index  %.1f", px); T(p, 0, r, b, C_FG);
        snprintf(b, sizeof b, "%+.2f%%", d * 100); TR(p, p->ncol, r, b, pc(d)); r++;
        ring_chart(p, r, 6, G.idx_hist, NULL, 365, C_HI); r += 6;
    }
    if (CFG.f_crypto && G.cidx_base > 0) {
        double cx = 1000.0 * index_value(1) / G.cidx_base;
        float prev = G.hist_n ? G.cidx_hist[(G.hist_pos - 1 + HIST) % HIST] : 0;
        double d = prev > 0 ? cx / prev - 1 : 0;
        snprintf(b, sizeof b, "Crypto    %.1f  %s", cx, G.m.c_bull ? "bull" : "bear"); T(p, 0, r, b, C_CYAN);
        snprintf(b, sizeof b, "%+.2f%%", d * 100); TR(p, p->ncol, r, b, pc(d)); r++;
        ring_chart(p, r, 3, G.cidx_hist, NULL, 365, C_CYAN); r += 3;
    }
    T(p, 0, r++, "chart: the last year", C_DARK);
    /* movers, side by side */
    int nm = 8;
    int up[8], dn[8], nu = top_movers(up, nm, 0), nd = top_movers(dn, nm, 1);
    band(p, r, "UP TODAY", C_UP); T(p, half + 1, r, "DOWN TODAY", C_DN); r++;
    for (int k = 0; k < nm; k++) {
        if (k < nu) { const Asset *a = &G.a[up[k]]; T(p, 0, r + k, a->tk, asset_color(a)); snprintf(b, sizeof b, "%+.1f%%", day_chg(a) * 100); TR(p, half - 1, r + k, b, C_UP); }
        if (k < nd) { const Asset *a = &G.a[dn[k]]; T(p, half + 1, r + k, a->tk, asset_color(a)); snprintf(b, sizeof b, "%+.1f%%", day_chg(a) * 100); TR(p, p->ncol, r + k, b, C_DN); }
    }
    r += nm + 1;
    /* the economy and rates */
    static const char *PH[] = { "expansion", "peak", "contraction", "trough", "recovery" };
    band(p, r, "ECONOMY", C_HI); T(p, half + 1, r, "RATES", C_HI); r++;
    if (G.m.phase < 5) T(p, 0, r, PH[G.m.phase], C_FG);
    snprintf(b, sizeof b, "policy %5.2f%%", G.m.rate * 100); T(p, half + 1, r, b, C_FG); r++;
    snprintf(b, sizeof b, "GDP    %+.2f%%", G.m.gdp * 100); T(p, 0, r, b, G.m.gdp >= 0 ? C_UP : C_DN);
    snprintf(b, sizeof b, "2y     %5.2f%%", G.m.y2 * 100); T(p, half + 1, r, b, C_FG); r++;
    snprintf(b, sizeof b, "infl.  %5.2f%%", G.m.infl * 100); T(p, 0, r, b, G.m.infl > 0.04f ? C_ORANGE : C_FG);
    snprintf(b, sizeof b, "10y    %5.2f%%", G.m.y10 * 100); T(p, half + 1, r, b, C_FG); r++;
    snprintf(b, sizeof b, "unemp. %5.2f%%", G.m.unemp * 100); T(p, 0, r, b, C_FG);
    if (G.m.inverted) T(p, half + 1, r, "curve inverted", C_DN);
    r += 2;
    /* the watchlist */
    band(p, r++, "WATCHLIST", C_HI);
    int any = 0;
    for (int k = 0; k < G.nwatch && r < p->nrow; k++) {
        const Asset *a = &G.a[G.watch[k]];
        if (a->delisted) continue;
        T(p, 0, r, a->tk, asset_color(a));
        T(p, 6, r, a->name, C_DIM);
        price_txt(b, a->price); TR(p, p->ncol - 9, r, b, C_FG);
        snprintf(b, sizeof b, "%+.2f%%", day_chg(a) * 100); TR(p, p->ncol, r, b, pc(day_chg(a)));
        r++; any = 1;
    }
    if (!any) T(p, 0, r, "Empty: press W on a stock.", C_DARK);
}

static void side_title(const Pane *pl, const Pane *pr) {
    int s = fs * 2;
    const char *t = "PicoMarket";
    for (int i = 0; t[i]; i++) px_char(pl->x0 + i * CW * s, pl->y0 + fh, t[i], PALETTE[C_HI], s);
    T(pl, 0, 4, "for Windows", C_DIM);
    T(pl, 0, 6, "A stock and crypto market", C_FG);
    T(pl, 0, 7, "simulator.", C_FG);
    int r = 0;
    band(pr, r++, "KEYS", C_HI);
    static const char *K[][2] = {
        { "Arrows", "move" }, { "Enter", "choose" }, { "Esc", "back" },
        { "1-0", "switch screens" }, { "B / S", "buy / sell" }, { "Space", "start / pause the clock" },
        { "+ / -", "clock speed" }, { "F1", "help" }, { "F10", "admin menu" },
        { "F11", "full screen" }, { "Alt+Enter", "full screen" }, { "Ctrl+Q", "save and quit" },
    };
    for (unsigned i = 0; i < sizeof K / sizeof *K; i++) { T(pr, 0, r, K[i][0], C_HI); T(pr, 11, r, K[i][1], C_FG); r++; }
}

static void panels_draw(void) {
    panels_next = plat_ms() + 500;
    if (!bb) return;
    int sw = gx;                                   /* each side's width */
    uint32_t bg = PALETTE[C_BG];
    if (dirty_all) {                               /* the whole window: margins too */
        px_fill(0, 0, cw_, ch_, bg);
        for (int y = 0; y < SCR_H; y++) {          /* and the game picture again */
            uint8_t row4[SCR_W / 2];
            for (int x = 0; x < SCR_W; x += 2) row4[x >> 1] = (uint8_t)(gpix[y * SCR_W + x] << 4 | gpix[y * SCR_W + x + 1]);
            plat_lcd_row(y, row4);
        }
        dirty_all = 0;
    }
    need_present = 1;
    int need = 24 * CW;                            /* a side needs 24 columns at scale 1 */
    if (sw < need) return;
    px_fill(0, 0, sw, ch_, bg);
    px_fill(gx + SCR_W * scale, 0, cw_ - gx - SCR_W * scale, ch_, bg);
    int pad = fw;
    Pane pl = { pad, fh / 2, (sw - 2 * pad) / fw, (ch_ - fh) / fh };
    Pane pr = { gx + SCR_W * scale + pad, fh / 2, (sw - 2 * pad) / fw, (ch_ - fh) / fh };
    /* thin rules next to the game */
    px_fill(gx - 1, 0, 1, ch_, PALETTE[C_DARK]);
    px_fill(gx + SCR_W * scale, 0, 1, ch_, PALETTE[C_DARK]);
    if (!U.have_game || U.screen == SCR_MENU || U.screen == SCR_NEWGAME || U.screen == SCR_SCEN || U.screen == SCR_EDIT) {
        side_title(&pl, &pr);
        return;
    }
    side_left(&pl);
    side_right(&pr);
}

void view_resize(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w != cw_ || h != ch_ || !bb) {
        free(bb); cw_ = w; ch_ = h;
        bb = calloc((size_t)w * h, 4);
    }
    scale = h / SCR_H; if (w / SCR_W < scale) scale = w / SCR_W;
    if (scale < 1) scale = 1;
    gx = (w - SCR_W * scale) / 2; gy = (h - SCR_H * scale) / 2;
    if (gy < 0) gy = 0;
    if (gx < 0) gx = 0;
    /* panel text: as big as fits 32 columns in a side, at most 2x the game's
     * own scale */
    fs = 1;
    while (fs < 3 && gx / ((fs + 1) * CW) >= 34 && (fs + 1) <= scale) fs++;
    fw = CW * fs; fh = CH * fs;
    dirty_all = 1;
}
