/* Heatmap, Futures & FX screen, and the trade review page. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include "ui.h"

static float ret_n(const Asset *a, int d) {
    int av = bars_available((int)(a - G.a));
    if (d > av) d = av;
    if (d <= 0) return 0;
    float c = bar_close(a, (G.hist_pos - d + HIST * 2) % HIST);
    return c > 0 ? a->price / c - 1 : 0;
}

static void short_money(char *o, double v) {
    const char *s = v < 0 ? "-" : "";
    double a = fabs(v);
    if (a >= 1e12) sprintf(o, "%s%s%.1fT", s, CUR, a / 1e12);
    else if (a >= 1e9) sprintf(o, "%s%s%.1fB", s, CUR, a / 1e9);
    else if (a >= 1e6) sprintf(o, "%s%s%.1fM", s, CUR, a / 1e6);
    else if (a >= 1e4) sprintf(o, "%s%s%.1fK", s, CUR, a / 1e3);
    else sprintf(o, "%s%s%.0f", s, CUR, a);
}

static void signed_money(char *o, double v) {
    char b[28]; short_money(b, fabs(v));
    sprintf(o, "%c%s", v < 0 ? '-' : '+', b);
}

/* ===================== heatmap ===================== */
typedef struct { int16_t x, y, w, h; } Rect;
typedef struct { Rect r; uint8_t ai; } Tile;
static Tile tiles[MAX_STOCKS + MAX_COINS];
static int ntile;
static const char *HM_METRIC[3] = { "day %", "20-day %", "60-day %" };

static double hm_weight(const Asset *a) {
    return (double)a->price * (a->crypto ? a->supply : a->shares);
}

/* split items (sorted, largest first) into rectangles: halve by weight,
 * cutting across the longer side, so tiles stay close to square */
static void split(const double *w, int n, Rect r, Rect *out) {
    if (n <= 0) return;
    if (n == 1) { out[0] = r; return; }
    double tot = 0;
    for (int i = 0; i < n; i++) tot += w[i];
    double acc = 0; int k = 1; double best = 1e30;
    for (int i = 0; i < n - 1; i++) {
        acc += w[i];
        double d = fabs(acc - tot / 2);
        if (d < best) { best = d; k = i + 1; }
    }
    acc = 0;
    for (int i = 0; i < k; i++) acc += w[i];
    double f = tot > 0 ? acc / tot : 0.5;
    Rect a = r, b = r;
    if (r.w >= r.h) { a.w = (int16_t)lround(r.w * f); b.x = (int16_t)(r.x + a.w); b.w = (int16_t)(r.w - a.w); }
    else { a.h = (int16_t)lround(r.h * f); b.y = (int16_t)(r.y + a.h); b.h = (int16_t)(r.h - a.h); }
    split(w, k, a, out);
    split(w + k, n - k, b, out + k);
}

static void sort_desc(int *idx, double *w, int n) {
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && w[j] > w[j - 1]; j--) {
            double t = w[j]; w[j] = w[j - 1]; w[j - 1] = t;
            int u = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = u;
        }
}

static Rect sec_rect[NUM_SECTORS];
static int sec_used[NUM_SECTORS], nsec;

static void hm_layout(void) {
    static int idx[MAX_STOCKS + MAX_COINS];
    static double w[MAX_STOCKS + MAX_COINS];
    static Rect out[MAX_STOCKS + MAX_COINS];
    int sids[NUM_SECTORS]; double sw[NUM_SECTORS]; Rect srs[NUM_SECTORS];
    int crypto = U.heat_crypto;
    ntile = 0; nsec = 0;
    for (int s = 0; s < NUM_SECTORS; s++) {
        double t = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->sector != s || a->delisted || a->stable || is_fund(a) || a->crypto != crypto) continue;
            t += hm_weight(a);
        }
        if (t > 0) { sids[nsec] = s; sw[nsec] = t; nsec++; }
    }
    sort_desc(sids, sw, nsec);
    Rect all = { 0, (int16_t)ROWY(3), SCR_W, (int16_t)(ROWY(23) - ROWY(3)) };
    split(sw, nsec, all, srs);
    for (int k = 0; k < nsec; k++) {
        int s = sids[k];
        sec_used[k] = s; sec_rect[k] = srs[k];
        Rect r = srs[k];
        if (r.h >= 36 && r.w >= 30) { r.y += CH; r.h -= CH; }   /* room for the sector's name */
        int n = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->sector != s || a->delisted || a->stable || is_fund(a) || a->crypto != crypto) continue;
            idx[n] = i; w[n] = hm_weight(a); n++;
        }
        sort_desc(idx, w, n);
        split(w, n, r, out);
        for (int i = 0; i < n; i++) { tiles[ntile].r = out[i]; tiles[ntile].ai = (uint8_t)idx[i]; ntile++; }
    }
    if (U.heat_sel >= ntile) U.heat_sel = ntile ? ntile - 1 : 0;
}

static float hm_value(const Asset *a) {
    if (U.heat_metric == 1) return ret_n(a, 20);
    if (U.heat_metric == 2) return ret_n(a, 60);
    return a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
}

static int hm_colour(float v, int *fg) {
    float s = U.heat_metric == 0 ? 0.01f : U.heat_metric == 1 ? 0.04f : 0.08f;
    *fg = C_FG;
    if (v >= 2 * s) { *fg = C_BG; return C_UP; }
    if (v >= s / 2) return C_UPBG;
    if (v <= -2 * s) { *fg = C_BG; return C_DN; }
    if (v <= -s / 2) return C_DNBG;
    return C_DARK;
}

void scr_heat(void) {
    hm_layout();
    gfx_text(0, 2, U.heat_crypto ? "HEATMAP  crypto" : "HEATMAP  stocks", C_HI, -1);
    gfx_textf(17, 2, C_DIM, -1, "colour: %s", HM_METRIC[U.heat_metric]);
    {   /* legend */
        float s = U.heat_metric == 0 ? 0.01f : U.heat_metric == 1 ? 0.04f : 0.08f;
        float vs[5] = { -2 * s, -s, 0, s, 2 * s };
        for (int k = 0; k < 5; k++) {
            int fg, bg = hm_colour(vs[k], &fg);
            gfx_fill((38 + 3 * k) * CW, ROWY(2), 3 * CW - 1, CH - 1, bg);
        }
        gfx_text(37, 2, "-", C_DIM, -1); gfx_text(53 - 1, 2, "+", C_DIM, -1);
    }
    gfx_fill(0, ROWY(3), SCR_W, ROWY(23) - ROWY(3), C_BG);
    for (int k = 0; k < nsec; k++) {
        Rect r = sec_rect[k];
        if (r.h >= 36 && r.w >= 30) {
            gfx_fill(r.x, r.y, r.w - 1, CH - 1, C_PANEL);
            char nm[24]; snprintf(nm, sizeof nm, "%s", sector_name(sec_used[k]));
            int maxc = (r.w - 3) / CW; if (maxc < (int)strlen(nm)) nm[maxc > 0 ? maxc : 0] = 0;
            gfx_text_px(r.x + 2, r.y, nm, C_DIM, -1);
        }
    }
    for (int t = 0; t < ntile; t++) {
        const Asset *a = &G.a[tiles[t].ai];
        Rect r = tiles[t].r;
        if (r.w < 2 || r.h < 2) continue;
        float v = hm_value(a);
        int fg, bg = hm_colour(v, &fg);
        gfx_fill(r.x, r.y, r.w - 1, r.h - 1, bg);
        int len = (int)strlen(a->tk);
        char p[12]; fmt_pct(p, v);
        if (r.w >= len * 2 * CW + 4 && r.h >= 2 * CH + CH + 6) {
            int y = r.y + (r.h - 3 * CH) / 2;
            for (int c = 0; c < len; c++) gfx_char_scaled(r.x + (r.w - len * 2 * CW) / 2 + c * 2 * CW, y, a->tk[c], 2, fg);
            gfx_text_px(r.x + (r.w - (int)strlen(p) * CW) / 2, y + 2 * CH + 2, p, fg, -1);
        } else if (r.w >= len * CW + 3 && r.h >= CH + 1) {
            int two = r.h >= 2 * CH + 2 && r.w >= (int)strlen(p) * CW + 3;
            int y = r.y + (r.h - (two ? 2 : 1) * CH) / 2;
            gfx_text_px(r.x + (r.w - len * CW) / 2, y, a->tk, fg, -1);
            if (two) gfx_text_px(r.x + (r.w - (int)strlen(p) * CW) / 2, y + CH, p, fg, -1);
        }
        if (G.acc[0].pos[tiles[t].ai] != 0 && r.w >= 6 && r.h >= 6) gfx_fill(r.x + r.w - 5, r.y + 1, 3, 3, C_HI);   /* you hold it */
    }
    if (ntile) {
        Rect r = tiles[U.heat_sel].r;
        gfx_box(r.x, r.y, r.w - 1, r.h - 1, C_HI);
        if (r.w > 4 && r.h > 4) gfx_box(r.x + 1, r.y + 1, r.w - 3, r.h - 3, C_BG);
        const Asset *a = &G.a[tiles[U.heat_sel].ai];
        char cap[32], p[16], pr[24];
        short_money(cap, hm_weight(a) * 1e6); fmt_pct(p, hm_value(a)); fmt_price(pr, a->price);
        gfx_textf(0, 23, asset_color(a), -1, "%-5s", a->tk);
        gfx_textf(6, 23, C_DIM, -1, "%.14s", sector_name(a->sector));
        gfx_textf(21, 23, C_FG, -1, "%s", pr);
        gfx_text(31, 23, p, pct_color(hm_value(a)), -1);
        gfx_textf(40, 23, C_DIM, -1, "cap %s", cap);
    } else gfx_text(2, 10, "Nothing to show.", C_DIM, -1);
}

static void hm_move(int dx, int dy) {
    if (!ntile) return;
    Rect s = tiles[U.heat_sel].r;
    float cx = s.x + s.w / 2.0f, cy = s.y + s.h / 2.0f;
    int best = -1; float bd = 1e30f;
    for (int t = 0; t < ntile; t++) {
        if (t == U.heat_sel) continue;
        Rect r = tiles[t].r;
        float x = r.x + r.w / 2.0f - cx, y = r.y + r.h / 2.0f - cy;
        float along = x * dx + y * dy, across = fabsf(x * dy) + fabsf(y * dx);
        /* must lie ahead; touching tiles first */
        int overlap = dx ? (r.y < s.y + s.h && r.y + r.h > s.y) : (r.x < s.x + s.w && r.x + r.w > s.x);
        if (along <= 0) continue;
        float d = along + across * (overlap ? 0.5f : 3.0f);
        if (d < bd) { bd = d; best = t; }
    }
    if (best >= 0) U.heat_sel = best;
}

int key_heat(int k) {
    hm_layout();
    if (k == K_LEFT) { hm_move(-1, 0); return 1; }
    if (k == K_RIGHT) { hm_move(1, 0); return 1; }
    if (k == K_UP) { hm_move(0, -1); return 1; }
    if (k == K_DOWN) { hm_move(0, 1); return 1; }
    if (k == K_ENTER && ntile) { ui_goto_asset(tiles[U.heat_sel].ai); return 1; }
    if (k == 'v' || k == 'V') { U.heat_metric = (U.heat_metric + 1) % 3; return 1; }
    if ((k == 't' || k == 'T') && CFG.f_crypto) { U.heat_crypto = !U.heat_crypto; U.heat_sel = 0; return 1; }
    if (ntile) {
        int side;
        if (is_trade_key(k, &side)) { ticket_open(tiles[U.heat_sel].ai, side); return 1; }
    }
    return 0;
}

/* ===================== futures & currencies ===================== */
static const char *DRV_NAME[NUM_DRV] = { "PX index future", "Crude oil future", "Gold future",
                                         "Euro / US dollar", "Pound / US dollar", "US dollar / yen", "Aussie / US dollar" };
static const char *FX_BASE[NUM_DRV] = { 0, 0, 0, "EUR", "GBP", "USD", "AUD" };
static const char *FX_QUOTE[NUM_DRV] = { 0, 0, 0, "USD", "USD", "JPY", "USD" };
static const int LOTS[] = { 1, 2, 5, 10, 20, 50, 100 };
#define NLOTS 7

static void drv_px(char *o, int i, float p) {
    if (i >= NUM_FUT) sprintf(o, i == D_JPY ? "%.3f" : "%.5f", p);
    else sprintf(o, p >= 1000 ? "%.1f" : "%.2f", p);
}

static void drv_chart(int x, int y, int w, int h, int i) {
    const Drv *d = &G.d[i];
    int n = G.d_hist_n;
    gfx_box(x, y, w, h, C_DARK);
    if (n < 2) return;
    float lo = 1e9f, hi = -1e9f;
    for (int k = 0; k < n; k++) {
        float v = d->h[(G.d_hist_pos - n + k + DRV_HIST * 2) % DRV_HIST];
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    float now = logf(drv_price(i) / d->base) * 4096.0f;
    if (now < lo) lo = now;
    if (now > hi) hi = now;
    if (hi - lo < 8) { hi += 4; lo -= 4; }
    int px = -1, py = 0;
    for (int k = 0; k <= n; k++) {
        float v = k < n ? d->h[(G.d_hist_pos - n + k + DRV_HIST * 2) % DRV_HIST] : now;
        int xx = x + 2 + (w - 4) * k / n;
        int yy = y + h - 3 - (int)((v - lo) / (hi - lo) * (h - 6));
        if (px >= 0) gfx_line(px, py, xx, yy, v >= d->h[(G.d_hist_pos - n + DRV_HIST * 2) % DRV_HIST] ? C_UP : C_DN);
        px = xx; py = yy;
    }
    char a[16], b[16];
    drv_px(a, i, d->base * expf(hi / 4096.0f)); drv_px(b, i, d->base * expf(lo / 4096.0f));
    gfx_text_px(x + 3, y + 2, a, C_DIM, C_BG);
    gfx_text_px(x + 3, y + h - CH - 1, b, C_DIM, C_BG);
}

void scr_deriv(void) {
    char a[32], b[32];
    if (U.dsel < 0 || U.dsel >= NUM_DRV) U.dsel = 0;
    gfx_text(0, 2, "FUTURES & CURRENCIES", C_HI, -1);
    short_money(a, drv_margin()); short_money(b, free_cash(0));
    gfx_textf(22, 2, C_DIM, -1, "margin %s  free %s", a, b);
    gfx_rows(3, 1, C_PANEL);
    gfx_text(0, 3, " CONTRACT    PRICE   DAY%  BASIS    POS    OPEN P&L", C_DIM, C_PANEL);
    for (int i = 0; i < NUM_DRV; i++) {
        int row = 4 + i + (i >= NUM_FUT);
        if (i == NUM_FUT) { gfx_text(1, row - 1, "currencies", C_DARK, -1); gfx_text(29, row - 1, "CARRY", C_DIM, -1); }
        const Drv *d = &G.d[i];
        int sel = i == U.dsel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        float p = drv_price(i), dc = d->prev > 0 ? p / d->prev - 1 : 0;
        char ps[24], ch[16], ex[24] = "", pos[24] = "", pl[32] = "";
        drv_px(ps, i, p); fmt_pct(ch, dc);
        if (i < NUM_FUT) {
            float s = i == D_PX ? (G.idx_base > 0 ? (float)(1000.0 * index_value(0) / G.idx_base) : p) : d->spot;
            sprintf(ex, "%+.2f%%", (p / s - 1) * 100);
        } else sprintf(ex, "%+.2f%%", (drv_us_rate(i, 1) - drv_us_rate(i, 0)) * 100);
        if (d->qty) {
            double q = d->qty;
            if (i < NUM_FUT || fabs(q) < 1000) sprintf(pos, "%+g", q);
            else if (fabs(q) < 1e6) sprintf(pos, "%+.0fK", q / 1e3);
            else sprintf(pos, "%+.1fM", q / 1e6);
            signed_money(pl, drv_pnl(i, d->qty, d->avg, p));
        }
        gfx_text(1, row, DRV_TK[i], C_ORANGE, bg);
        gfx_textf(8, row, C_FG, bg, "%10s", ps);
        gfx_textf(19, row, pct_color(dc), bg, "%6s", ch);
        gfx_textf(27, row, C_DIM, bg, "%7s", ex);
        gfx_textf(35, row, d->qty < 0 ? C_DN : C_HI, bg, "%6s", pos);
        if (d->qty) gfx_textf(42, row, pl[0] == '-' ? C_DN : C_UP, bg, "%10s", pl);
    }
    /* the selected contract */
    int i = U.dsel;
    const Drv *d = &G.d[i];
    float p = drv_price(i);
    gfx_rows(12, 1, C_PANEL);
    gfx_textf(0, 12, C_DIM, C_PANEL, " %s", DRV_NAME[i]);
    gfx_textf(36, 12, C_HI, C_PANEL, "lot x%d", LOTS[U.dlots]);
    drv_chart(0, ROWY(13), 21 * CW, 9 * CH, i);
    gfx_text(1, 22, "60 days", C_DARK, -1);
    int c = 23, r = 13;
    char s1[32], s2[32];
    if (i < NUM_FUT) {
        float s = i == D_PX ? (G.idx_base > 0 ? (float)(1000.0 * index_value(0) / G.idx_base) : p) : d->spot;
        drv_px(s1, i, s); drv_px(s2, i, p);
        gfx_textf(c, r++, C_FG, -1, "Spot %s  future %s", s1, s2);
        gfx_textf(c, r++, C_DIM, -1, "%s: %s", p >= s ? "contango" : "backwardation",
                  i == D_PX ? "rates vs dividends" : i == D_OIL ? "storage vs scarcity" : "rates vs lease");
        short_money(s1, drv_notional(i, 1, p));
        gfx_textf(c, r++, C_FG, -1, "1 contract = %s", s1);
        short_money(s1, drv_notional(i, 1, p) * (i == D_OIL ? 0.12 : 0.08));
        gfx_textf(c, r++, C_FG, -1, "Margin %s each", s1);
        gfx_textf(c, r++, C_FG, -1, "Expires in %d day%s", drv_days_left(), drv_days_left() == 1 ? "" : "s");
        gfx_textf(c, r++, C_DIM, -1, CFG.fut_roll ? "then rolls to next month" : "then settles at spot");
    } else {
        gfx_textf(c, r++, C_FG, -1, "%s rate %.2f%%", FX_BASE[i], drv_us_rate(i, 1) * 100);
        gfx_textf(c, r++, C_FG, -1, "%s rate %.2f%%", FX_QUOTE[i], drv_us_rate(i, 0) * 100);
        float cy = drv_us_rate(i, 1) - drv_us_rate(i, 0);
        gfx_textf(c, r++, cy >= 0 ? C_UP : C_DN, -1, "Long earns %+.2f%%/yr", cy * 100);
        short_money(s1, drv_notional(i, 1000, p));
        gfx_textf(c, r++, C_FG, -1, "1 lot = 1,000 %s", FX_BASE[i]);
        gfx_textf(c, r++, C_DIM, -1, "  (%s, margin %d%%)", s1, i == D_AUD ? 5 : 4);
        gfx_textf(c, r++, C_DIM, -1, "Rate gap moves the pair");
    }
    r++;
    if (d->qty) {
        drv_px(s1, i, d->avg);
        gfx_textf(c, r++, d->qty > 0 ? C_UP : C_DN, -1, "%s %g @ %s", d->qty > 0 ? "Long" : "Short", fabs(d->qty), s1);
        signed_money(s1, drv_pnl(i, d->qty, d->avg, p));
        gfx_textf(c, r++, C_FG, -1, "Open P&L %s", s1);
    } else gfx_text(c, r++, "No position", C_DARK, -1);
}

static void drv_order(int i, double q) {
    char m[64];
    int ok = drv_trade(i, q, m, sizeof m);
    ui_msg(ok ? C_UP : C_DN, "%s", m);
}

int key_deriv(int k) {
    if (k == K_UP) { if (U.dsel > 0) U.dsel--; return 1; }
    if (k == K_DOWN) { if (U.dsel < NUM_DRV - 1) U.dsel++; return 1; }
    if (k == '[' || k == K_LEFT) { if (U.dlots > 0) U.dlots--; return 1; }
    if (k == ']' || k == K_RIGHT) { if (U.dlots < NLOTS - 1) U.dlots++; return 1; }
    double q = LOTS[U.dlots] * drv_step(U.dsel);
    if (k == 'b' || k == 'B' || k == 'c' || k == 'C') { drv_order(U.dsel, q); return 1; }
    if (k == 's' || k == 'S' || k == 'h' || k == 'H') { drv_order(U.dsel, -q); return 1; }
    if (k == 'x' || k == 'X') {
        if (G.d[U.dsel].qty) drv_order(U.dsel, -G.d[U.dsel].qty);
        else ui_msg(C_DIM, "No %s position", DRV_TK[U.dsel]);
        return 1;
    }
    return 0;
}

/* commands: buy OIL 2, sell EURUSD 5000, close PX; returns 1 if tk was a contract */
int drv_command(int side, const char *tk, const char *qs) {
    int i = find_drv(tk);
    if (i < 0) return 0;
    if (!CFG.f_futures) { ui_msg(C_DN, "Futures & currencies are off in Settings"); return 1; }
    double have = G.d[i].qty, q;
    if (!qs) { U.dsel = i; U.screen = SCR_DERIV; return 1; }
    if (!strcmp(qs, "all") || !strcmp(qs, "ALL")) q = fabs(have);
    else q = atof(qs);
    double st = drv_step(i);
    q = floor(q / st + 1e-9) * st;
    if (q <= 0) { ui_msg(C_DN, "%s trades in steps of %g", DRV_TK[i], st); return 1; }
    int buy = side == SIDE_BUY || side == SIDE_COVER;
    if (side == SIDE_SELL && have > 0 && q > have) q = have;
    if (side == SIDE_COVER && have < 0 && q > -have) q = -have;
    drv_order(i, buy ? q : -q);
    return 1;
}

int drv_close_cmd(const char *tk) {
    int i = find_drv(tk);
    if (i < 0) return 0;
    if (G.d[i].qty) drv_order(i, -G.d[i].qty); else ui_msg(C_DN, "No %s position", DRV_TK[i]);
    return 1;
}

/* ===================== trade review ===================== */
static void rev_line(int col, int row, const RevTrade *t) {
    if (!t->tk[0]) return;
    char m[32]; signed_money(m, t->pnl);
    float days = (t->t_close - t->t_open) / (float)HOURS_PER_DAY;
    gfx_textf(col, row, C_FG, -1, "%-6.6s", t->tk);
    gfx_text(col + 7, row, t->side > 0 ? "L" : "S", t->side > 0 ? C_UP : C_DN, -1);
    gfx_textf(col + 9, row, t->pnl >= 0 ? C_UP : C_DN, -1, "%7.7s", m);
    gfx_textf(col + 17, row, C_DIM, -1, "%+4.0f%%", t->pct * 100);
    gfx_textf(col + 22, row, C_DIM, -1, days >= 10 ? "%3.0fd" : "%3.1fd", days);
}

void port_review(void) {
    char a[32], b[32];
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " TRADE REVIEW  (each round trip: open to flat)", C_DIM, C_PANEL);
    uint32_t n = G.rv_n;
    if (!n) {
        gfx_text(1, 9, "No finished trades yet. A trade counts once", C_DIM, -1);
        gfx_text(1, 10, "the position is closed (or flips side).", C_DIM, -1);
    } else {
        int losses = (int)(n - G.rv_wins);
        gfx_textf(0, 8, C_FG, -1, "Trades %u", n);
        gfx_textf(13, 8, C_FG, -1, "Win rate %.0f%%", 100.0 * G.rv_wins / n);
        gfx_textf(30, 8, C_FG, -1, "Avg hold %.1f days", G.rv_hours / n / HOURS_PER_DAY);
        short_money(a, G.rv_wins ? G.rv_won / G.rv_wins : 0);
        short_money(b, losses ? G.rv_lost / losses : 0);
        gfx_textf(0, 9, C_UP, -1, "Avg win %s", a);
        gfx_textf(17, 9, C_DN, -1, "Avg loss %s", b);
        if (G.rv_lost > 0) gfx_textf(36, 9, C_FG, -1, "Profit f. %.2f", G.rv_won / G.rv_lost);
        signed_money(a, (G.rv_won - G.rv_lost) / n);
        gfx_textf(0, 10, C_DIM, -1, "Expectancy %s a trade", a);
    }
    if (G.n_probes) {
        short_money(a, G.fines);
        gfx_textf(30, 10, C_DN, -1, "Fines %s (%u)", a, G.n_fines);
    }
    if (CFG.f_tax || G.tax_paid > 0) {
        short_money(a, G.tax_paid); short_money(b, CFG.tax_when == 1 ? tax_due() : 0);
        gfx_textf(0, 11, C_ORANGE, -1, "Tax paid %s", a);
        if (CFG.f_tax && CFG.tax_when == 1) gfx_textf(17, 11, C_ORANGE, -1, "due at year end %s", b);
        if (G.tax_carry > 0) { short_money(a, G.tax_carry); gfx_textf(39, 11, C_DIM, -1, "losses %s", a); }
    }
    gfx_text(0, 12, "BEST", C_UP, -1);
    gfx_text(0, 18, "WORST", C_DN, -1);
    gfx_text(27, 12, "RECENT", C_HI, -1);
    for (int k = 0; k < REV_TOP; k++) {
        rev_line(0, 13 + k, &G.rv_best[k]);
        rev_line(0, 19 + k, &G.rv_worst[k]);
        rev_line(27, 13 + k, &G.rv_recent[k]);
    }
    /* open round trips, longest first */
    gfx_text(27, 18, "OPEN, LONGEST HELD", C_DIM, -1);
    int used[REV_SLOTS] = { 0 };
    int now = G.day * HOURS_PER_DAY + G.hour;
    for (int r = 0; r < 4; r++) {
        int best = -1;
        for (int s = 0; s < REV_SLOTS; s++)
            if (!used[s] && G.rv_open[s] >= 0 && G.rv_cost[s] > 0 && (best < 0 || G.rv_open[s] < G.rv_open[best])) best = s;
        if (best < 0) break;
        used[best] = 1;
        const char *tk = best >= MAX_ASSETS ? DRV_TK[best - MAX_ASSETS] : G.a[best].tk;
        gfx_textf(27, 19 + r, C_FG, -1, "%-6.6s %5.1f days", tk, (now - G.rv_open[best]) / (float)HOURS_PER_DAY);
    }
}
