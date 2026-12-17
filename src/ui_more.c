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
    if (a >= 1e6) { int n = sprintf(o, "%s%s", s, CUR); fmt_short(o + n, a, 1); }
    else if (a >= 1e4) sprintf(o, "%s%s%.1fK", s, CUR, a / 1e3);
    else sprintf(o, "%s%s%.0f", s, CUR, a);
}

static void signed_money(char *o, double v) {
    char b[28]; short_money(b, fabs(v));
    sprintf(o, "%c%s", v < 0 ? '-' : '+', b);
}

/* ===================== heatmap ===================== */
typedef struct { int16_t x, y, w, h; } Rect;
typedef struct { Rect r; uint16_t ai; } Tile;
int heat_tile_at(int x, int y);
static Tile tiles[MAX_STOCKS + MAX_COINS + MAX_BONDS];
static int ntile;
static const char *HM_METRIC[3] = { "day %", "20-day %", "60-day %" };
static const char *HM_MODE[3] = { "Stocks", "Crypto", "Bonds" };
enum { HM_STOCKS, HM_CRYPTO, HM_BONDS };

static int hm_mode_ok(int m) {
    return m == HM_STOCKS || (m == HM_CRYPTO && CFG.f_crypto) || (m == HM_BONDS && CFG.f_bonds && G.nbonds);
}

/* what the current view shows: stocks, coins (not stablecoins) or bond funds */
static int hm_shows(const Asset *a) {
    if (a->delisted) return 0;
    switch (U.heat_mode) {
        case HM_CRYPTO: return a->crypto && !a->stable;
        case HM_BONDS:  return a->bond;
        default:        return is_stock(a);
    }
}

/* bond funds go in two groups: government, and credit & inflation */
static int hm_group(const Asset *a) {
    if (!a->bond) return a->sector;
    return (a->sector == SEC_B_HY || a->sector == SEC_B_INFL || a->sector == SEC_B_MUNI) ? SEC_B_HY : SEC_B_GOV2;
}
static const char *hm_group_name(int g) {
    if (U.heat_mode != HM_BONDS) return sector_name(g);
    return g == SEC_B_HY ? "Credit" : "Government";
}

static double hm_weight(const Asset *a) {
    if (a->bond) {   /* fund sizes: T-bills and the 10-year are the big ones */
        static const float SZ[MAX_BONDS] = { 1.0f, 1.4f, 0.8f, 1.2f, 0.7f, 0.5f, 0.6f };
        int k = a->sector - SEC_B_GOV2;
        return SZ[k >= 0 && k < MAX_BONDS ? k : 0];
    }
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

static float hm_value(const Asset *a) {
    if (U.heat_metric == 1) return ret_n(a, 20);
    if (U.heat_metric == 2) return ret_n(a, 60);
    return a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
}

static Rect sec_rect[NUM_SECTORS];
static int sec_used[NUM_SECTORS], nsec;
static float sec_avg[NUM_SECTORS];
#define HM_TOP ROWY(4)
#define HM_BOT ROWY(R_END - 1)

typedef struct {   /* layout scratch, in the shared UI scratch area */
    double w[MAX_STOCKS + MAX_COINS + MAX_BONDS];
    Rect out[MAX_STOCKS + MAX_COINS + MAX_BONDS];
    int idx[MAX_STOCKS + MAX_COINS + MAX_BONDS];
} HmScratch;
_Static_assert(sizeof(HmScratch) <= UI_SCRATCH, "heatmap scratch too big");

static void hm_layout(void) {
    HmScratch *hs = (HmScratch *)ui_scratch;
    int *idx = hs->idx; double *w = hs->w; Rect *out = hs->out;
    int sids[NUM_SECTORS]; double sw[NUM_SECTORS]; Rect srs[NUM_SECTORS];
    if (!hm_mode_ok(U.heat_mode)) U.heat_mode = HM_STOCKS;
    ntile = 0; nsec = 0;
    for (int s = 0; s < NUM_SECTORS; s++) {
        double t = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (!hm_shows(a) || hm_group(a) != s) continue;
            t += hm_weight(a);
        }
        if (t > 0) { sids[nsec] = s; sw[nsec] = t; nsec++; }
    }
    sort_desc(sids, sw, nsec);
    Rect all = { 0, (int16_t)HM_TOP, SCR_W, (int16_t)(HM_BOT - HM_TOP) };
    split(sw, nsec, all, srs);
    for (int k = 0; k < nsec; k++) {
        int s = sids[k];
        sec_used[k] = s; sec_rect[k] = srs[k];
        Rect r = srs[k];
        /* a 1-pixel moat around each group, and a header band when there's room */
        r.x += 1; r.y += 1; r.w -= 1; r.h -= 1;
        if (r.h >= 36 && r.w >= 30) { r.y += CH + 1; r.h -= CH + 1; }
        int n = 0; double vs = 0, ws = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (!hm_shows(a) || hm_group(a) != s) continue;
            idx[n] = i; w[n] = hm_weight(a);
            vs += w[n] * hm_value(a); ws += w[n]; n++;
        }
        sec_avg[k] = ws > 0 ? (float)(vs / ws) : 0;
        sort_desc(idx, w, n);
        split(w, n, r, out);
        for (int i = 0; i < n; i++) { tiles[ntile].r = out[i]; tiles[ntile].ai = (uint16_t)idx[i]; ntile++; }
    }
    if (U.heat_sel >= ntile) U.heat_sel = ntile ? ntile - 1 : 0;
}

/* the colour scale: a move of `scale` is a strong colour; crypto swings more, bonds less */
static float hm_scale(void) {
    static const float S[3] = { 0.01f, 0.04f, 0.08f };
    float s = S[U.heat_metric];
    if (U.heat_mode == HM_CRYPTO) s *= 3;
    if (U.heat_mode == HM_BONDS) s *= 0.25f;
    return s;
}

/* nine shades from the 16-colour palette: solid colours with checkerboard
 * blends between them (-4 deep red .. 0 grey .. +4 bright green) */
static int hm_level(float v) {
    float s = hm_scale(), a = fabsf(v) / s;
    int l = a < 0.2f ? 0 : a < 0.6f ? 1 : a < 1.0f ? 2 : a < 1.6f ? 3 : 4;
    return v < 0 ? -l : l;
}
static void hm_shade(int l, int *c1, int *c2) {
    static const uint8_t UPC[5][2] = { { C_DARK, C_DARK }, { C_UPBG, C_DARK }, { C_UPBG, C_UPBG }, { C_UP, C_UPBG }, { C_UP, C_UP } };
    static const uint8_t DNC[5][2] = { { C_DARK, C_DARK }, { C_DNBG, C_DARK }, { C_DNBG, C_DNBG }, { C_DN, C_DNBG }, { C_DN, C_DN } };
    const uint8_t *c = l >= 0 ? UPC[l] : DNC[-l];
    *c1 = c[0]; *c2 = c[1];
}
static void hm_fill(int x, int y, int w, int h, int l) {
    int c1, c2; hm_shade(l, &c1, &c2);
    if (c1 == c2) { gfx_fill(x, y, w, h, c1); return; }
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) gfx_pixel(xx, yy, ((xx ^ yy) & 1) ? c1 : c2);
}
static void round_corners(int x, int y, int w, int h, int bg) {
    if (w < 6 || h < 6) return;
    gfx_pixel(x, y, bg); gfx_pixel(x + w - 1, y, bg);
    gfx_pixel(x, y + h - 1, bg); gfx_pixel(x + w - 1, y + h - 1, bg);
}
/* text that stays readable on any shade: dark text on the brightest tiles,
 * light text with a drop shadow elsewhere */
static void shadow_text(int x, int y, const char *t, int l) {
    if (l == 4 || l == -4) { gfx_text_px(x, y, t, C_BG, -1); return; }
    gfx_text_px(x + 1, y + 1, t, C_BG, -1);
    gfx_text_px(x, y, t, C_FG, -1);
}
static void shadow_big(int x, int y, const char *t, int l) {
    int len = (int)strlen(t), dark = (l == 4 || l == -4);
    for (int c = 0; c < len; c++) {
        if (!dark) gfx_char_scaled(x + c * 2 * CW + 1, y + 1, t[c], 2, C_BG);
        gfx_char_scaled(x + c * 2 * CW, y, t[c], 2, dark ? C_BG : C_FG);
    }
}

void scr_heat(void) {
    hm_layout();
    /* title and view tabs */
    gfx_text(0, 2, "HEATMAP", C_HI, -1);
    int col = 9;
    for (int m = 0; m < 3; m++) {
        int ok = hm_mode_ok(m), on = m == U.heat_mode;
        int len = (int)strlen(HM_MODE[m]);
        if (on) gfx_fill(col * CW, ROWY(2) - 1, (len + 2) * CW, CH + 1, C_SEL);
        gfx_text(col + 1, 2, HM_MODE[m], on ? C_HI : ok ? C_LIGHT : C_DARK, -1);
        col += len + 3;
    }
    gfx_textf(COLS - 9, 2, C_DIM, -1, "%9s", HM_METRIC[U.heat_metric]);
    {   /* legend: nine shades, labelled at the ends */
        float s = hm_scale() * 1.6f;
        char lo[12], hi[12];
        if (s < 0.0995f) { sprintf(lo, "-%.1f%%", s * 100); sprintf(hi, "+%.1f%%", s * 100); }
        else { sprintf(lo, "-%.0f%%", s * 100); sprintf(hi, "+%.0f%%", s * 100); }
        int sw = 14, x0 = 6 * CW + 2, y = ROWY(3) + 1;
        gfx_textf(0, 3, C_DIM, -1, "%5s", lo);
        for (int l = -4; l <= 4; l++) {
            int x = x0 + (l + 4) * sw;
            hm_fill(x, y, sw - 1, CH - 3, l);
        }
        gfx_text_px(x0 + 9 * sw + 3, ROWY(3), hi, C_DIM, -1);
        gfx_fill((COLS - 17) * CW, y + 2, 5, 5, C_BG); gfx_fill((COLS - 17) * CW + 1, y + 3, 3, 3, C_HI);
        gfx_text(COLS - 16, 3, "you hold it", C_DIM, -1);
    }
    gfx_fill(0, HM_TOP, SCR_W, HM_BOT - HM_TOP, C_BG);
    for (int k = 0; k < nsec; k++) {
        Rect r = sec_rect[k];
        r.x += 1; r.y += 1; r.w -= 1; r.h -= 1;
        if (r.h >= 36 && r.w >= 30) {
            gfx_fill(r.x, r.y, r.w - 1, CH, C_PANEL);
            gfx_fill(r.x, r.y + CH - 1, r.w - 1, 1, C_DARK);
            char av[12]; fmt_pct(av, sec_avg[k]);
            int avc = (int)strlen(av), room = (r.w - 4) / CW;
            char nm[24]; snprintf(nm, sizeof nm, "%s", hm_group_name(sec_used[k]));
            int nl = (int)strlen(nm);
            int show_av = room >= (nl < 8 ? nl : 8) + avc + 1;   /* the name comes first */
            int maxc = room - (show_av ? avc + 1 : 0);
            if (maxc < (int)strlen(nm)) nm[maxc > 0 ? maxc : 0] = 0;
            gfx_text_px(r.x + 2, r.y, nm, C_LIGHT, -1);
            if (show_av) gfx_text_px(r.x + r.w - 2 - avc * CW, r.y, av, pct_color(sec_avg[k]), -1);
        }
    }
    for (int t = 0; t < ntile; t++) {
        const Asset *a = &G.a[tiles[t].ai];
        Rect r = tiles[t].r;
        if (r.w < 2 || r.h < 2) continue;
        float v = hm_value(a);
        int l = hm_level(v);
        hm_fill(r.x, r.y, r.w - 1, r.h - 1, l);
        round_corners(r.x, r.y, r.w - 1, r.h - 1, C_BG);
        int len = (int)strlen(a->tk);
        char p[12]; fmt_pct(p, v);
        if (r.w >= len * 2 * CW + 6 && r.h >= 3 * CH + 6) {
            int y = r.y + (r.h - 3 * CH) / 2;
            shadow_big(r.x + (r.w - len * 2 * CW) / 2, y, a->tk, l);
            shadow_text(r.x + (r.w - (int)strlen(p) * CW) / 2, y + 2 * CH + 2, p, l);
        } else if (r.w >= len * CW + 3 && r.h >= CH + 1) {
            int two = r.h >= 2 * CH + 2 && r.w >= (int)strlen(p) * CW + 3;
            int y = r.y + (r.h - (two ? 2 : 1) * CH) / 2;
            shadow_text(r.x + (r.w - len * CW) / 2, y, a->tk, l);
            if (two) shadow_text(r.x + (r.w - (int)strlen(p) * CW) / 2, y + CH, p, l);
        }
        if (G.ppos[tiles[t].ai] != 0 && r.w >= 9 && r.h >= 9) {   /* you hold it */
            gfx_fill(r.x + r.w - 8, r.y + 2, 5, 5, C_BG);
            gfx_fill(r.x + r.w - 7, r.y + 3, 3, 3, C_HI);
        }
    }
    if (ntile) {
        Rect r = tiles[U.heat_sel].r;
        gfx_box(r.x, r.y, r.w - 1, r.h - 1, C_HI);
        if (r.w > 4 && r.h > 4) gfx_box(r.x + 1, r.y + 1, r.w - 3, r.h - 3, C_HI);
        if (r.w > 6 && r.h > 6) gfx_box(r.x + 2, r.y + 2, r.w - 5, r.h - 5, C_BG);
        /* the mouse: the tile under it is outlined and described below */
        int hov = -1;
        if (ui_hover(0, ROWY(2), SCR_W, ROWY(R_END - 1) - ROWY(2))) hov = heat_tile_at(ui_mx, ui_my);
        if (hov >= 0 && hov != U.heat_sel) { Rect h = tiles[hov].r; gfx_box(h.x, h.y, h.w - 1, h.h - 1, C_FG); }
        int show = hov >= 0 ? hov : U.heat_sel;
        const Asset *a = &G.a[tiles[show].ai];
        char cap[32], p[16], pr[24];
        fmt_pct(p, hm_value(a)); fmt_price(pr, a->price);
        gfx_textf(0, R_END - 1, asset_color(a), -1, "%-5s", a->tk);
        if (a->bond) {
            gfx_textf(6, R_END - 1, C_DIM, -1, "%.14s", hm_group_name(hm_group(a)));
            gfx_textf(21, R_END - 1, C_FG, -1, "%s", pr);
            gfx_text(31, R_END - 1, p, pct_color(hm_value(a)), -1);
            gfx_textf(39, R_END - 1, C_DIM, -1, "yld %.1f%% dur %.0f", bond_yield(a) * 100, bond_duration(a));
        } else {
            short_money(cap, hm_weight(a) * 1e6);
            gfx_textf(6, R_END - 1, C_DIM, -1, "%.14s", sector_name(a->sector));
            gfx_textf(21, R_END - 1, C_FG, -1, "%s", pr);
            gfx_text(31, R_END - 1, p, pct_color(hm_value(a)), -1);
            gfx_textf(40, R_END - 1, C_DIM, -1, "cap %s", cap);
        }
    } else gfx_text(2, 10, "Nothing to show.", C_DIM, -1);
}

int heat_tile_at(int x, int y) {
    for (int t = 0; t < ntile; t++) {
        Rect r = tiles[t].r;
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return t;
    }
    return -1;
}
/* a click picks a tile; a click on the picked one opens it */
int heat_click(int x, int y) {
    int t = heat_tile_at(x, y);
    if (t < 0) return 0;
    if (t == U.heat_sel) ui_goto_asset(tiles[t].ai); else U.heat_sel = t;
    return 1;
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
    if (k == 't' || k == 'T') {   /* stocks -> crypto -> bonds, skipping views turned off */
        int m = U.heat_mode;
        do m = (m + 1) % 3; while (!hm_mode_ok(m));
        if (m != U.heat_mode) { U.heat_mode = m; U.heat_sel = 0; }
        return 1;
    }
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

static double drv_mrate(int i) { return i == D_OIL ? 0.12 : i < NUM_FUT ? 0.08 : i == D_AUD ? 0.05 : 0.04; }
static float drv_spot(int i, float p) {
    return i == D_PX ? (G.idx_base > 0 ? (float)(1000.0 * index_value(0) / G.idx_base) : p) : G.d[i].spot;
}

void scr_deriv(void) {
    char a[32], b[32], s1[32], s2[32];
    if (U.dsel < 0 || U.dsel >= NUM_DRV) U.dsel = 0;
    /* the account: margin held, free cash, open P&L over everything */
    double m = drv_margin(), fr = free_cash(0), tot = 0; int npos = 0;
    for (int i = 0; i < NUM_DRV; i++) if (G.d[i].qty) { tot += drv_pnl(i, G.d[i].qty, G.d[i].avg, drv_price(i)); npos++; }
    short_money(a, m); short_money(b, fr);
    gfx_textf(1, 2, C_DIM, -1, "MARGIN");
    gfx_text(8, 2, a, m > 0 ? C_ORANGE : C_FG, -1);
    {   /* how much of your cash the margin ties up */
        float f = m + fr > 0 ? (float)(m / (m + fr)) : 0; if (f > 1) f = 1;
        int x = 15 * CW, y = ROWY(2) + 3, w = 8 * CW;
        gfx_fill(x, y, w, CH - 6, C_DARK);
        if (f > 0) gfx_fill(x, y, (int)(w * f) < 2 ? 2 : (int)(w * f), CH - 6, f > 0.5f ? C_DN : C_ORANGE);
    }
    gfx_textf(24, 2, C_DIM, -1, "FREE");
    gfx_text(29, 2, b, C_FG, -1);
    signed_money(a, tot);
    gfx_text(37, 2, "P&L", C_DIM, -1);
    gfx_textf(41, 2, npos ? (tot >= 0 ? C_UP : C_DN) : C_DARK, -1, "%11s", npos ? a : "flat");
    /* the contracts, in two sections */
    for (int i = 0; i < NUM_DRV; i++) {
        if (i == 0 || i == NUM_FUT) {
            int hr = i ? 4 + NUM_FUT : 3;
            gfx_rows(hr, 1, C_PANEL);
            gfx_text(1, hr, i ? "CURRENCIES" : "FUTURES", C_HI, C_PANEL);
            gfx_text(14, hr, "PRICE   DAY%", C_DIM, C_PANEL);
            gfx_text(27, hr, i ? " CARRY" : " BASIS", C_DIM, C_PANEL);
            gfx_text(37, hr, "POS     P&L", C_DIM, C_PANEL);
        }
        int row = 4 + i + (i >= NUM_FUT);
        const Drv *d = &G.d[i];
        int sel = i == U.dsel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        float p = drv_price(i), dc = d->prev > 0 ? p / d->prev - 1 : 0;
        char ps[24], ch[16], ex[24], pos[24] = "", pl[32] = "";
        drv_px(ps, i, p); fmt_pct(ch, dc);
        if (i < NUM_FUT) sprintf(ex, "%+.2f%%", (p / drv_spot(i, p) - 1) * 100);
        else sprintf(ex, "%+.2f%%", (drv_us_rate(i, 1) - drv_us_rate(i, 0)) * 100);
        if (d->qty) {
            double q = d->qty;
            if (i < NUM_FUT || fabs(q) < 1000) sprintf(pos, "%+g", q);
            else if (fabs(q) < 1e6) sprintf(pos, "%+.0fK", q / 1e3);
            else sprintf(pos, "%+.1fM", q / 1e6);
            signed_money(pl, drv_pnl(i, d->qty, d->avg, p));
        }
        gfx_text(0, row, d->qty ? "*" : " ", d->qty > 0 ? C_UP : C_DN, bg);
        gfx_text(1, row, DRV_TK[i], i < NUM_FUT ? C_ORANGE : C_CYAN, bg);
        gfx_textf(8, row, C_FG, bg, "%10s", ps);
        gfx_textf(19, row, pct_color(dc), bg, "%6s", ch);
        gfx_textf(27, row, i < NUM_FUT ? C_DIM : (ex[0] == '-' ? C_DN : C_UP), bg, "%7s", ex);
        gfx_textf(35, row, d->qty < 0 ? C_DN : C_HI, bg, "%6s", pos);
        if (d->qty) gfx_textf(42, row, pl[0] == '-' ? C_DN : C_UP, bg, "%10s", pl);
    }
    /* the selected contract: a chart on the left, its facts on the right */
    int i = U.dsel;
    const Drv *d = &G.d[i];
    float p = drv_price(i);
    gfx_rows(13, 1, C_PANEL);
    gfx_text(1, 13, DRV_TK[i], i < NUM_FUT ? C_ORANGE : C_CYAN, C_PANEL);
    gfx_textf(9, 13, C_FG, C_PANEL, "%s", DRV_NAME[i]);
    gfx_text(COLS - 8, 13, "60 days", C_DIM, C_PANEL);
    drv_chart(0, ROWY(14), 21 * CW, 8 * CH, i);
    int c = 23, r = 14;
#define KV(lbl, col, ...) do { gfx_text(c, r, lbl, C_DIM, -1); gfx_textf(c + 10, r++, col, -1, __VA_ARGS__); } while (0)
    if (i < NUM_FUT) {
        float sp = drv_spot(i, p);
        drv_px(s1, i, sp); drv_px(s2, i, p);
        KV("Spot", C_FG, "%s", s1);
        KV("Future", C_FG, "%s  %s", s2, p >= sp ? "contango" : "backwrd.");
        short_money(s1, drv_notional(i, 1, p)); short_money(s2, drv_notional(i, 1, p) * drv_mrate(i));
        KV("Contract", C_FG, "%s", s1);
        KV("Margin", C_FG, "%s (%.0f%%)", s2, drv_mrate(i) * 100);
        int dl = drv_days_left();
        KV("Expires", dl <= 3 ? C_ORANGE : C_FG, "%d day%s, %s", dl, dl == 1 ? "" : "s", CFG.fut_roll ? "rolls" : "settles");
        {   /* the month so far */
            int x = (c + 10) * CW, y = ROWY(r) + 4, w = 19 * CW;
            float f = 1 - (float)dl / FUT_CYCLE; if (f < 0) f = 0;
            gfx_fill(x, y, w, 3, C_DARK); gfx_fill(x, y, (int)(w * f), 3, dl <= 3 ? C_ORANGE : C_HI);
            r++;
        }
    } else {
        float cy = drv_us_rate(i, 1) - drv_us_rate(i, 0);
        KV("Rates", C_FG, "%s %.2f %s %.2f", FX_BASE[i], drv_us_rate(i, 1) * 100, FX_QUOTE[i], drv_us_rate(i, 0) * 100);
        KV("Carry", cy >= 0 ? C_UP : C_DN, "long %+.2f%%/yr", cy * 100);
        short_money(s1, drv_notional(i, 1000, p));
        KV("Lot", C_FG, "1,000 %s", FX_BASE[i]);
        KV("Worth", C_FG, "%s", s1);
        KV("Margin", C_FG, "%.0f%%", drv_mrate(i) * 100);
        gfx_text(c, r++, "The rate gap moves the pair", C_DARK, -1);
    }
    r = 20;
    if (d->qty) {
        drv_px(s1, i, d->avg);
        KV(d->qty > 0 ? "Long" : "Short", d->qty > 0 ? C_UP : C_DN, "%g @ %s", fabs(d->qty), s1);
        signed_money(s1, drv_pnl(i, d->qty, d->avg, p));
        KV("Open P&L", s1[0] == '-' ? C_DN : C_UP, "%s", s1);
    } else gfx_text(c, r, "No position", C_DARK, -1);
#undef KV
    /* what B and S will do */
    double q = LOTS[U.dlots] * drv_step(i);
    short_money(s1, drv_notional(i, q, p)); short_money(s2, drv_notional(i, q, p) * drv_mrate(i));
    int lr = WIDE ? 22 : 23;
    gfx_rows(lr, 1, C_PANEL);
    gfx_textf(1, lr, C_HI, C_PANEL, "[ x%-3d ]", LOTS[U.dlots]);
    gfx_textf(10, lr, C_FG, C_PANEL, "%g %s = %s, margin %s", q, i < NUM_FUT ? (q == 1 ? "contract" : "contracts") : FX_BASE[i], s1, s2);
    if (WIDE) {   /* and big, on the right */
        int c0 = 56;
        gfx_fill((c0 - 1) * CW, ROWY(2), SCR_W - (c0 - 1) * CW, ROWY(R_END) - ROWY(2), C_BG);
        gfx_fill((c0 - 1) * CW, ROWY(2), 1, ROWY(R_END) - ROWY(2) - 2, C_DARK);
        gfx_text(c0, 2, DRV_TK[i], i < NUM_FUT ? C_ORANGE : C_CYAN, -1);
        gfx_textf(c0 + 7, 2, C_FG, -1, "%s", DRV_NAME[i]);
        gfx_text(COLS - 8, 2, "60 days", C_DIM, -1);
        drv_chart(c0 * CW, ROWY(3), (COLS - c0) * CW - 2, (R_END - 4) * CH, i);
    }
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
    else if (!money_arg(qs, &q)) { ui_msg(C_DN, "'%s' is not a quantity (e.g. 5, 10k, 1m)", qs); return 1; }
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

/* ---- the review on a big screen: four tables side by side, then net worth ---- */
static void rev_head(int c0, int w, const char *t, int col) {
    gfx_fill(c0 * CW, ROWY(13), (w - 1) * CW, CH, C_PANEL);
    gfx_text(c0 + 1, 13, t, col, C_PANEL);
    gfx_text(c0 + 1, 14, "TICKER  SIDE        PROFIT   RETURN   HELD", C_DARK, -1);
}
static void rev_line_wide(int c0, int row, const RevTrade *t) {
    if (!t->tk[0]) return;
    char m[32], p[24]; fmt_money(m, fabs(t->pnl)); fmt_pct(p, t->pct);
    float days = (t->t_close - t->t_open) / (float)HOURS_PER_DAY;
    gfx_textf(c0 + 1, row, C_FG, -1, "%-7.7s", t->tk);
    gfx_text(c0 + 9, row, t->side > 0 ? "long" : "short", t->side > 0 ? C_UP : C_DN, -1);
    gfx_textf(c0 + 15, row, t->pnl >= 0 ? C_UP : C_DN, -1, "%c%12.12s", t->pnl >= 0 ? '+' : '-', m);
    gfx_textf(c0 + 29, row, pct_color(t->pct), -1, "%8.8s", p);
    gfx_textf(c0 + 38, row, C_DIM, -1, days >= 10 ? "%4.0fd" : "%4.1fd", days);
}
static void port_review_wide(void) {
    char a[32], b[32];
    uint32_t n = G.rv_n;
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " TRADE REVIEW  (each round trip: open to flat)", C_DIM, C_PANEL);
    gfx_text(COLS - 22, 7, "R: back to positions", C_DIM, C_PANEL);
    if (!n) gfx_text(1, 9, "No finished trades yet. A trade counts once the position is closed (or flips side).", C_DIM, -1);
    else {
        int losses = (int)(n - G.rv_wins);
        gfx_textf(1, 9, C_FG, -1, "Trades %u", n);
        gfx_textf(1, 10, C_FG, -1, "Won %u, lost %d", G.rv_wins, losses);
        gfx_textf(24, 9, C_FG, -1, "Win rate %.1f%%", 100.0 * G.rv_wins / n);
        gfx_textf(24, 10, C_FG, -1, "Avg hold %.1f days", G.rv_hours / n / HOURS_PER_DAY);
        fmt_money(a, G.rv_wins ? G.rv_won / G.rv_wins : 0); gfx_textf(50, 9, C_UP, -1, "Avg win  %s", a);
        fmt_money(b, losses ? G.rv_lost / losses : 0);     gfx_textf(50, 10, C_DN, -1, "Avg loss %s", b);
        fmt_money(a, G.rv_won); gfx_textf(80, 9, C_UP, -1, "Total won  %s", a);
        fmt_money(a, G.rv_lost); gfx_textf(80, 10, C_DN, -1, "Total lost %s", a);
        fmt_money(a, fabs(G.rv_won - G.rv_lost) / n);
        gfx_textf(112, 9, C_FG, -1, "Expectancy %c%s a trade", G.rv_won >= G.rv_lost ? '+' : '-', a);
        if (G.rv_lost > 0) gfx_textf(112, 10, C_FG, -1, "Profit factor %.2f", G.rv_won / G.rv_lost);
    }
    if (CFG.f_tax || G.tax_paid > 0) {
        fmt_money(a, G.tax_paid); gfx_textf(1, 11, C_ORANGE, -1, "Tax paid %s", a);
        if (CFG.f_tax && CFG.tax_when == 1) { fmt_money(b, tax_due()); gfx_textf(24, 11, C_ORANGE, -1, "Due at year end %s", b); }
        if (G.tax_carry > 0) { fmt_money(a, G.tax_carry); gfx_textf(50, 11, C_DIM, -1, "Losses carried %s", a); }
    }
    if (G.n_probes) { fmt_money(a, G.fines); gfx_textf(80, 11, C_DN, -1, "Fines %s (%u)", a, G.n_fines); }

    int w = (COLS - 30) / 3;
    rev_head(0, w, "BEST", C_UP); rev_head(w, w, "WORST", C_DN); rev_head(2 * w, w, "RECENT", C_HI);
    for (int k = 0; k < REV_TOP; k++) {
        rev_line_wide(0, 15 + k, &G.rv_best[k]);
        rev_line_wide(w, 15 + k, &G.rv_worst[k]);
        rev_line_wide(2 * w, 15 + k, &G.rv_recent[k]);
    }
    /* open round trips, longest first */
    int c0 = 3 * w;
    gfx_fill(c0 * CW, ROWY(13), (COLS - c0) * CW, CH, C_PANEL);
    gfx_text(c0 + 1, 13, "OPEN, LONGEST HELD", C_DIM, C_PANEL);
    gfx_text(c0 + 1, 14, "TICKER     HELD   BOOKED", C_DARK, -1);
    uint8_t used[REV_SLOTS] = { 0 };
    int now = G.day * HOURS_PER_DAY + G.hour;
    for (int r = 0; r < REV_TOP; r++) {
        int best = -1;
        for (int s = 0; s < REV_SLOTS; s++)
            if (!used[s] && G.rv_open[s] >= 0 && G.rv_cost[s] > 0 && (best < 0 || G.rv_open[s] < G.rv_open[best])) best = s;
        if (best < 0) { if (!r) gfx_text(c0 + 1, 15, "Nothing open.", C_DARK, -1); break; }
        used[best] = 1;
        const char *tk = best >= MAX_ASSETS ? DRV_TK[best - MAX_ASSETS] : G.a[best].tk;
        gfx_textf(c0 + 1, 15 + r, C_FG, -1, "%-7.7s", tk);
        gfx_textf(c0 + 8, 15 + r, C_DIM, -1, "%6.1fd", (now - G.rv_open[best]) / (float)HOURS_PER_DAY);
        fmt_short(a, fabs(G.rv_pnl[best]), 1);
        gfx_textf(c0 + 17, 15 + r, G.rv_pnl[best] >= 0 ? C_UP : C_DN, -1, "%c$%s", G.rv_pnl[best] >= 0 ? '+' : '-', a);
    }
    for (int i = 1; i < 4; i++) gfx_fill(i * w * CW - 4, ROWY(13), 1, ROWY(15 + REV_TOP) - ROWY(13), C_DARK);
    /* net worth, the last year */
    int cr = 16 + REV_TOP;
    gfx_rows(cr, 1, C_PANEL); gfx_text(1, cr, "NET WORTH  the last year", C_DIM, C_PANEL);
    if (R_END - cr - 1 >= 4) draw_series(0, ROWY(cr + 1), SCR_W, (R_END - cr - 1) * CH - 2, NULL, G.eq_hist, DAYS_PER_YEAR, C_HI);
}

void port_review(void) {
    if (WIDE && COLS >= 150) { port_review_wide(); return; }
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
    uint8_t used[REV_SLOTS] = { 0 };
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
