/* The ten in-game screens plus the main menu and new-game setup. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "ui.h"

#define LIST_TOP 4
#define LIST_ROWS (ROWS - 7)      /* 19 on the PicoCalc */
#define BIG_ROWS (LIST_ROWS / 2)  /* double-height rows in the big-text market view */

/* compact numbers that fit an 8-wide column: 1.234  123.45  12345  1.23M */
static void short_num(char *o, double v) {
    double a = v < 0 ? -v : v;
    if (a >= 1e9) fmt_short(o, v, 2);
    else if (a >= 1e7) sprintf(o, "%.1fM", v / 1e6);
    else if (a >= 1e5) sprintf(o, "%.0f", v);
    else if (a >= 1e3) sprintf(o, "%.1f", v);
    else if (a >= 1) sprintf(o, "%.2f", v);
    else sprintf(o, "%.4f", v);
}

static void short_money(char *o, double v) {
    if (v >= 1e6) { o[0] = '$'; fmt_short(o + 1, v, 1); }
    else if (v >= 1e3) sprintf(o, "$%.1fK", v / 1e3);
    else sprintf(o, "$%.0f", v);
}

/* double-size text at a pixel position */
static void big_text(int x, int y, const char *s, int fg) {
    for (; *s; s++, x += 2 * CW) if (*s != ' ') gfx_char_scaled(x, y, *s, 2, fg);
}

/* low and high over the last d trading days, today included */
static void range_days(const Asset *a, int d, float *lo, float *hi) {
    int av = bars_available((int)(a - G.a));
    if (d > av) d = av;
    *lo = a->lo; *hi = a->hi;
    if (a->price < *lo) *lo = a->price;
    if (a->price > *hi) *hi = a->price;
    for (int k = 1; k <= d; k++) {
        int j = (G.hist_pos - k + HIST * 2) % HIST;
        float l = bar_lo(a, j), h = bar_hi(a, j);
        if (l < *lo) *lo = l;
        if (h > *hi) *hi = h;
    }
}

int is_trade_key(int k, int *side) {
    switch (k) {
        case 'b': case 'B': *side = SIDE_BUY; return 1;
        case 's': case 'S': *side = SIDE_SELL; return 1;
        case 'h': case 'H':
            if (!CFG.f_short) { ui_msg(C_DIM, "Short selling is off in Settings"); return 0; }
            *side = SIDE_SHORT; return 1;
        case 'c': case 'C': *side = SIDE_COVER; return 1;
    }
    return 0;
}

static void scroll_fix(int *sel, int *scroll, int n, int rows) {
    if (ui_pan) {   /* a finger drag: move the list itself, the selection stays in view */
        int s = *scroll + ui_pan, max = n > rows ? n - rows : 0;
        *scroll = s < 0 ? 0 : s > max ? max : s;
        if (*sel < *scroll) *sel = *scroll;
        if (*sel >= *scroll + rows) *sel = *scroll + rows - 1;
        ui_pan = 0;
    }
    if (*sel >= n) *sel = n - 1;
    if (*sel < 0) *sel = 0;
    if (*sel < *scroll) *scroll = *sel;
    if (*sel >= *scroll + rows) *scroll = *sel - rows + 1;
    if (*scroll < 0) *scroll = 0;
}

static int nav(int k, int *sel, int n) {
    if (k == K_UP) { if (*sel > 0) (*sel)--; return 1; }
    if (k == K_DOWN) { if (*sel < n - 1) (*sel)++; return 1; }
    if (k == K_PGUP) { *sel -= 10; if (*sel < 0) *sel = 0; return 1; }
    if (k == K_PGDN) { *sel += 10; if (*sel > n - 1) *sel = n - 1; return 1; }
    if (k == K_HOME) { *sel = 0; return 1; }
    if (k == K_END) { *sel = n - 1; return 1; }
    return 0;
}

static float ret_days(const Asset *a, int d) {
    int av = bars_available((int)(a - G.a));
    if (d > av) d = av;
    if (d <= 0) return 0;
    float c = bar_close(a, (G.hist_pos - d + HIST * 2) % HIST);
    return c > 0 ? a->price / c - 1 : 0;
}

/* tiny sparkline of the last 20 closes */
static void spark(int x, int y, int w, int h, const Asset *a) {
    int av = bars_available((int)(a - G.a));
    int n = 20 < av ? 20 : av;
    if (n < 1) return;
    float lo = a->price, hi = a->price;
    for (int k = 0; k < n; k++) {
        float v = bar_close(a, (G.hist_pos - n + k + HIST * 2) % HIST);
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (hi <= lo) hi = lo * 1.001f + 1e-9f;
    int px = -1, py = 0;
    int col = a->price >= bar_close(a, (G.hist_pos - n + HIST * 2) % HIST) ? C_UP : C_DN;
    for (int k = 0; k <= n; k++) {
        float v = k == n ? a->price : bar_close(a, (G.hist_pos - n + k + HIST * 2) % HIST);
        int cx = x + k * (w - 1) / n, cy = y + (int)((hi - v) / (hi - lo) * (h - 1));
        if (px >= 0) gfx_line(px, py, cx, cy, col);
        px = cx; py = cy;
    }
}

/* ================= 1: market ================= */
static const char *FILTER_NAMES[NUM_F] = { "ALL", "STOCKS", "CRYPTO", "BONDS", "ETFS", "WATCHLIST" };
/* one list for the market and portfolio screens: each fills it before use */
static int alist[MAX_ASSETS + MAX_OPTS];

static const char *SORT_NAMES[NUM_SORT] = { "list", "day%", "20d%", "$vol", "cap", "price" };

/* which way each price moved on the last tick: the price cell flashes while the clock runs */
static int8_t tick_dir(int i) {
    static float snap[MAX_ASSETS]; static int8_t dir[MAX_ASSETS]; static int32_t stamp = -1;
    int32_t now = G.day * 24 + G.hour;
    if (now != stamp) {
        for (int j = 0; j < G.nassets; j++) {
            float p = G.a[j].price;
            dir[j] = stamp < 0 || !(snap[j] > 0) ? 0 : p > snap[j] ? 1 : p < snap[j] ? -1 : 0;
            snap[j] = p;
        }
        stamp = now;
    }
    return U.running ? dir[i] : 0;
}

/* the ticker cell flashes instead, in the views without a price column */
static void tick_cell(int row, int i, int sel) {
    int td = sel ? 0 : tick_dir(i);
    if (td) gfx_fill(CW - 1, ROWY(row) + 1, 5 * CW + 2, CH - 2, td > 0 ? C_UPBG : C_DNBG);
}

/* ================= wide screens: shared parts ================= */
/* a selection band over columns c0..c0+n-1 only */
static void hl_span(int row, int c0, int n, int bg) {
    int y = ROWY(row);
    gfx_fill(c0 * CW, y, n * CW + 1, CH, bg);
    if (bg == C_SEL) gfx_fill(c0 * CW, y, 2, CH, C_HI);
    else if (bg == C_PANEL) gfx_fill(c0 * CW, y + CH - 1, n * CW + 1, 1, C_DARK);
}
/* a section title over columns c0..c0+n-1 */
static void pane_title(int row, int c0, int n, const char *t, int fg) {
    hl_span(row, c0, n, C_PANEL);
    gfx_text(c0 + 1, row, t, fg, -1);
}
static void news_for(int ai, int c0, int r0, int r1, int w);

/* everything about one asset in a pane: columns c0.., rows r0..r1-1 */
void detail_pane(int ai, int c0, int r0, int r1) {
    const Asset *a = &G.a[ai];
    int w = COLS - c0;
    char b1[24], b2[24], b3[24];
    pane_title(r0, c0, w, "", C_HI);
    gfx_text(c0 + 1, r0, a->tk, asset_color(a), -1);
    gfx_textf(c0 + 7, r0, C_FG, -1, "%.*s", w - 22, a->name);
    gfx_textf(COLS - 14, r0, C_DIM, -1, "%13s", sector_name(a->sector));
    float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
    fmt_price(b1, a->price); fmt_pct(b2, dc);
    gfx_text(c0 + 1, r0 + 1, b1, C_FG, -1);
    gfx_text(c0 + 2 + (int)strlen(b1), r0 + 1, b2, pct_color(dc), -1);
    fmt_price(b1, bid_of(a)); fmt_price(b3, ask_of(a));
    gfx_textf(COLS - 1 - (int)strlen(b1) - (int)strlen(b3) - 10, r0 + 1, C_DIM, -1, "bid %s  ask %s", b1, b3);
    int ch_rows = (r1 - r0) / 3; if (ch_rows < 6) ch_rows = 6;
    int days = 90;
    draw_chart(c0 * CW + 2, ROWY(r0 + 2), w * CW - 4, ch_rows * CH, ai, days, 0);
    int r = r0 + 2 + ch_rows;
    gfx_textf(c0 + 1, r, C_DIM, -1, "O %s  H %s  L %s  %dd", (fmt_price(b1, a->open), b1), (fmt_price(b2, a->hi), b2), (fmt_price(b3, a->lo), b3), days);
    r += 2;
    int half = w / 2;
    pane_title(r, c0, half - 1, a->etf ? "INDEX FUND" : a->bond ? "BOND FUND" : a->crypto ? "NETWORK" : "FUNDAMENTALS", C_DIM);
    pane_title(r, c0 + half, w - half, "ORDER BOOK", C_DIM);
    fund_lines(ai, c0 + 1, r + 1, r + 9);
    book_side(c0 + half + 1, r + 1, ai, 1);
    book_side(c0 + half + 1, r + 1, ai, 0);
    gfx_fill((c0 + half + 2) * CW, ROWY(r + 6), 20 * CW, 1, C_DARK);
    r += 10;
    float pos = G.ppos[ai];
    if (pos != 0) {
        hl_span(r, c0, w, C_PANEL);
        fmt_qty(b1, a, pos); fmt_price(b2, G.pavg[ai]);
        float pnl = (a->price - G.pavg[ai]) * pos;
        float pp = G.pavg[ai] > 0 ? (a->price / G.pavg[ai] - 1) * (pos > 0 ? 1 : -1) : 0;
        fmt_money(b3, pnl);
        gfx_textf(c0 + 1, r, C_FG, -1, "%s %s @ %s", pos > 0 ? "LONG" : "SHORT", b1, b2);
        gfx_textf(c0 + half, r, pct_color(pnl), -1, "%s %+.1f%%", b3, pp * 100);
    } else gfx_text(c0 + 1, r, "No position.  B buys, S sells.", C_DIM, -1);
    r += 2;
    if (r < r1 - 1) {
        pane_title(r, c0, w, "NEWS", C_DIM);
        news_for(ai, c0 + 1, r + 1, r1, w - 2);
    }
}

/* fundamentals in lines, for the detail pane */
void fund_lines(int ai, int c0, int r0, int r1) {
    const Asset *a = &G.a[ai];
    char b1[24]; int r = r0;
    (void)r1;
    if (a->bond) {
        gfx_textf(c0, r++, C_FG, -1, "Yield %.2f%%", bond_yield(a) * 100);
        gfx_textf(c0, r++, C_FG, -1, "Duration %.1f yrs", bond_duration(a));
        gfx_textf(c0, r++, C_FG, -1, "Policy rate %.2f%%", G.m.rate * 100);
        gfx_textf(c0, r++, G.m.y10 < G.m.y2 ? C_DN : C_FG, -1, "Curve %+.2f%%", (G.m.y10 - G.m.y2) * 100);
    } else if (a->crypto) {
        fmt_money(b1, (double)a->price * a->supply * 1e6);
        gfx_textf(c0, r++, C_FG, -1, "Cap %s", b1);
        gfx_textf(c0, r++, C_FG, -1, "Supply %.1fM", a->supply);
        gfx_textf(c0, r++, C_FG, -1, "Inflation %.1f%%/yr", a->inflation * 100);
        gfx_textf(c0, r++, C_FG, -1, "Adoption %+.0f%%", a->growth * 100);
        gfx_textf(c0, r++, C_FG, -1, "Cycle %s", G.m.c_bull ? "bull" : "bear");
    } else if (a->etf) {
        gfx_textf(c0, r++, C_FG, -1, "Tracks %s", a->etf_sec == 255 ? "every stock" : sector_name(a->etf_sec));
        gfx_text(c0, r++, "Pays dividends monthly", C_DIM, -1);
    } else {
        float ttm = a->last_eps * 4;
        fmt_money(b1, (double)a->price * a->shares * 1e6);
        gfx_textf(c0, r++, C_FG, -1, "Cap %s", b1);
        if (ttm > 0) gfx_textf(c0, r++, C_FG, -1, "P/E %.1f", a->price / ttm); else gfx_text(c0, r++, "P/E n/a (loss)", C_FG, -1);
        gfx_textf(c0, r++, C_FG, -1, "EPS %.2f est %.2f", a->last_eps, a->est_eps);
        gfx_textf(c0, r++, C_FG, -1, "Rev %.0fM gr %+.0f%%", a->revenue, a->growth * 100);
        gfx_textf(c0, r++, C_FG, -1, "Margin %.1f%%", a->margin * 100);
        gfx_textf(c0, r++, C_FG, -1, "Debt %.0fM", a->debt);
        float y = a->payout > 0 && a->last_eps > 0 ? ttm * a->payout / a->price : 0;
        gfx_textf(c0, r++, C_FG, -1, "Yield %.1f%%", y * 100);
    }
    gfx_textf(c0, r++, C_DIM, -1, "Beta %.2f  Vol %.0f%%", a->beta, a->vol * 100);
    if (G.reveal) { fmt_price(b1, a->fair); gfx_textf(c0, r++, C_MAG, -1, "Fair %s", b1); }
}

/* the latest news about one asset (or all of it with ai < 0), wrapped to w */
static void news_for(int ai, int c0, int r0, int r1, int w) {
    int r = r0;
    for (int k = 0; k < G.news_n && r < r1; k++) {
        const News *nw = &G.news[(G.news_head - 1 - k + MAX_NEWS * 2) % MAX_NEWS];
        if (ai >= 0 && nw->asset != ai) continue;
        if (!CFG.f_crypto && nw->asset < G.nassets && G.a[nw->asset].crypto) continue;
        int col = nw->tone > 0 ? C_UP : nw->tone < 0 ? C_DN : C_FG;
        const char *t = nw->text; int len = (int)strlen(t), first = 1;
        char d[16]; snprintf(d, sizeof d, "D%d", nw->day + 1);
        while (len > 0 && r < r1) {
            int lw = w - 6, cut = len;
            if (cut > lw) { cut = lw; while (cut > 0 && t[cut] != ' ') cut--; if (cut <= 0) cut = lw; }
            if (first) gfx_text(c0, r, d, C_DARK, -1);
            gfx_textf(c0 + 6, r, first ? col : C_DIM, -1, "%.*s", cut, t);
            r++; first = 0;
            t += cut; len -= cut; while (*t == ' ') { t++; len--; }
        }
    }
    if (r == r0) gfx_text(c0, r0, "No news yet.", C_DARK, -1);
}

/* ================= 1: market, wide ================= */
enum { MC_TICK, MC_NAME, MC_SECTOR, MC_PRICE, MC_DAY, MC_20D, MC_1Y, MC_BID, MC_ASK, MC_HIGH, MC_LOW,
       MC_VOL, MC_CAP, MC_PE, MC_YLD, MC_POS, MC_PNL, MC_SPARK, NUM_MC };
static const struct { const char *h; int w, right; } MCOL[NUM_MC] = {
    { "TICK", 5, 0 }, { "NAME", 18, 0 }, { "SECTOR", 11, 0 }, { "PRICE", 10, 1 }, { "DAY%", 7, 1 }, { "20D%", 7, 1 },
    { "1Y%", 7, 1 }, { "BID", 9, 1 }, { "ASK", 9, 1 }, { "HIGH", 9, 1 }, { "LOW", 9, 1 }, { "$VOL", 7, 1 },
    { "CAP", 7, 1 }, { "P/E", 5, 1 }, { "YLD", 5, 1 }, { "POS", 9, 1 }, { "P&L", 9, 1 }, { "", 10, 0 },
};
/* which columns appear first as the table gets wider */
static const uint8_t MC_ORDER[NUM_MC] = { MC_TICK, MC_PRICE, MC_DAY, MC_20D, MC_NAME, MC_POS, MC_PNL, MC_SPARK, MC_VOL,
                                          MC_CAP, MC_SECTOR, MC_1Y, MC_PE, MC_YLD, MC_BID, MC_ASK, MC_HIGH, MC_LOW };

static void mc_cell(int c, const Asset *a, int i, char *o, int *col) {
    float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
    float ttm = a->last_eps * 4;
    *col = C_FG; o[0] = 0;
    switch (c) {
        case MC_TICK: strcpy(o, a->tk); *col = asset_color(a); break;
        case MC_NAME: snprintf(o, 24, "%s", a->name); *col = C_DIM; break;
        case MC_SECTOR: snprintf(o, 24, "%s", sector_name(a->sector)); *col = C_DARK; break;
        case MC_PRICE: fmt_price(o, a->price); break;
        case MC_DAY: fmt_pct(o, dc); *col = pct_color(dc); break;
        case MC_20D: fmt_pct(o, ret_days(a, 20)); *col = pct_color(ret_days(a, 20)); break;
        case MC_1Y: fmt_pct(o, ret_days(a, 250)); *col = pct_color(ret_days(a, 250)); break;
        case MC_BID: fmt_price(o, bid_of(a)); *col = C_UP; break;
        case MC_ASK: fmt_price(o, ask_of(a)); *col = C_DN; break;
        case MC_HIGH: fmt_price(o, a->hi); *col = C_DIM; break;
        case MC_LOW: fmt_price(o, a->lo); *col = C_DIM; break;
        case MC_VOL: { double dv = (double)a->vol_today * a->price;
            if (dv >= 1e9) sprintf(o, "%.1fB", dv / 1e9); else if (dv >= 1e6) sprintf(o, "%.1fM", dv / 1e6); else sprintf(o, "%.0fK", dv / 1e3);
            *col = C_DIM; break; }
        case MC_CAP: { double cp = a->etf || a->bond ? 0 : a->crypto ? (double)a->price * a->supply * 1e6 : (double)a->price * a->shares * 1e6;
            if (cp > 0) short_money(o, cp); else strcpy(o, "-"); break; }
        case MC_PE: if (!is_stock(a)) strcpy(o, "-"); else if (ttm > 0) { float q = a->price / ttm; sprintf(o, q >= 999 ? ">999" : "%.0f", q); } else strcpy(o, "loss"); break;
        case MC_YLD: if (a->bond) sprintf(o, "%.1f%%", bond_yield(a) * 100);
            else if (is_stock(a)) sprintf(o, "%.1f%%", a->payout > 0 && a->last_eps > 0 ? ttm * a->payout / a->price * 100 : 0.0);
            else strcpy(o, "-");
            *col = C_DIM; break;
        case MC_POS: if (G.ppos[i]) fmt_qty(o, a, G.ppos[i]); *col = G.ppos[i] < 0 ? C_DN : C_HI; break;
        case MC_PNL: if (G.ppos[i]) { float pnl = (a->price - G.pavg[i]) * G.ppos[i]; short_money(o, pnl < 0 ? -pnl : pnl);
                         memmove(o + 1, o, strlen(o) + 1); o[0] = pnl < 0 ? '-' : '+'; *col = pct_color(pnl); } break;
    }
}

static void scr_market_wide(void) {
    int *list = alist;
    int n = visible_assets(list);
    int pane = COLS >= 140;
    int lw = pane ? COLS - 54 : COLS;            /* the table's width */
    scroll_fix(&U.msel, &U.mscroll, n, LIST_ROWS);
    double si = G.idx_base > 0 ? 1000.0 * index_value(0) / G.idx_base : 0;
    float ip = G.hist_n ? (float)(si / G.idx_hist[(G.hist_pos - 1 + HIST) % HIST] - 1) : 0;
    char p[16]; fmt_pct(p, ip);
    gfx_textf(0, 2, C_HI, -1, "%s (%d)", FILTER_NAMES[U.filter], n);
    gfx_textf(16, 2, C_DIM, -1, "sort:%s%s", SORT_NAMES[U.sort], U.sort == SORT_LIST ? "" : U.sort_rev ? " lo-hi" : " hi-lo");
    gfx_textf(lw - 24, 2, C_DIM, -1, "PX %.1f", si);
    gfx_text(lw - 8, 2, p, pct_color(ip), -1);
    /* lay the columns out: as many as fit, in the order of MC_ORDER, shown left to right by id */
    int on[NUM_MC] = { 0 }, used = 1;
    for (int k = 0; k < NUM_MC; k++) { int c = MC_ORDER[k]; if (used + MCOL[c].w + 1 <= lw) { on[c] = 1; used += MCOL[c].w + 1; } }
    int x[NUM_MC], cx = 1, extra = 0, nshown = 0;
    for (int c = 0; c < NUM_MC; c++) nshown += on[c];
    if (nshown > 1) extra = (lw - used) / nshown;   /* spread what is left */
    if (extra > 3) extra = 3;
    hl_span(3, 0, lw, C_PANEL);
    for (int c = 0; c < NUM_MC; c++) {
        if (!on[c]) continue;
        x[c] = cx;
        if (MCOL[c].right) gfx_textf(cx, 3, C_DIM, -1, "%*s", MCOL[c].w, MCOL[c].h); else gfx_text(cx, 3, MCOL[c].h, C_DIM, -1);
        cx += MCOL[c].w + 1 + extra;
    }
    for (int r = 0; r < LIST_ROWS && U.mscroll + r < n; r++) {
        int i = list[U.mscroll + r];
        const Asset *a = &G.a[i];
        int row = LIST_TOP + r, sel = U.mscroll + r == U.msel;
        if (sel) hl_span(row, 0, lw, C_SEL);
        int td = sel ? 0 : tick_dir(i);
        for (int c = 0; c < NUM_MC; c++) {
            if (!on[c]) continue;
            if (c == MC_SPARK) { spark(x[c] * CW + 2, ROWY(row) + 2, MCOL[c].w * CW - 2, CH - 4, a); continue; }
            char o[32]; int col;
            mc_cell(c, a, i, o, &col);
            o[MCOL[c].w] = 0;
            if (c == MC_PRICE && td) { gfx_fill(x[c] * CW, ROWY(row) + 1, MCOL[c].w * CW + 2, CH - 2, td > 0 ? C_UPBG : C_DNBG); col = td > 0 ? C_UP : C_DN; }
            if (MCOL[c].right) gfx_textf(x[c], row, col, -1, "%*s", MCOL[c].w, o); else gfx_text(x[c], row, o, col, -1);
        }
    }
    if (n == 0) gfx_text(2, LIST_TOP + 1, U.filter == F_WATCH ? "Watchlist empty: press W on an asset." : "Nothing here.", C_DIM, -1);
    gfx_textf(0, R_END - 1, C_DIM, -1, "%d/%d", n ? U.msel + 1 : 0, n);
    if (pane) {
        gfx_fill(lw * CW + 2, ROWY(2), 1, ROWY(R_END) - ROWY(2) - 2, C_DARK);
        if (n) detail_pane(list[U.msel], lw + 1, 2, R_END);
    }
}

void scr_market(void) {
    if (WIDE) { scr_market_wide(); return; }
    int *list = alist;
    int n = visible_assets(list);
    scroll_fix(&U.msel, &U.mscroll, n, CFG.mview == 3 ? BIG_ROWS : LIST_ROWS);
    double si = G.idx_base > 0 ? 1000.0 * index_value(0) / G.idx_base : 0;
    gfx_textf(0, 2, C_HI, -1, "%s (%d)", FILTER_NAMES[U.filter], n);
    gfx_textf(16, 2, C_DIM, -1, "sort:%s%s", SORT_NAMES[U.sort], U.sort == SORT_LIST ? "" : U.sort_rev ? " lo-hi" : " hi-lo");
    float ip = G.hist_n ? (float)(si / G.idx_hist[(G.hist_pos - 1 + HIST) % HIST] - 1) : 0;
    char p[12]; fmt_pct(p, ip);
    gfx_textf(29, 2, C_DIM, -1, "PX %.1f", si);
    gfx_text(46, 2, p, pct_color(ip), -1);
    gfx_rows(3, 1, C_PANEL);
    /* columns: every field keeps at least one blank column before the next */
    gfx_text(1, 3, "TICK", C_DIM, C_PANEL);
    if (CFG.mview == 0) {
    gfx_text(10, 3, "PRICE", C_DIM, C_PANEL);
    gfx_text(19, 3, "DAY%", C_DIM, C_PANEL);
    gfx_text(27, 3, "20D%", C_DIM, C_PANEL);
    gfx_text(34, 3, "$VOL", C_DIM, C_PANEL);
    gfx_text(43, 3, "POS", C_DIM, C_PANEL);
    }
    if (CFG.mview == 0) for (int r = 0; r < LIST_ROWS && U.mscroll + r < n; r++) {
        int i = list[U.mscroll + r];
        const Asset *a = &G.a[i];
        int row = LIST_TOP + r;
        int sel = U.mscroll + r == U.msel;
        int bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        char pr[16], ch[12], m20[12], vs[16], ps[16];
        fmt_price(pr, a->price);
        float dc = a->price / a->prev_close - 1;
        fmt_pct(ch, dc);
        fmt_pct(m20, ret_days(a, 20));
        fmt_money(vs, (double)a->vol_today * a->price);
        /* trim money to a compact form */
        double dv = (double)a->vol_today * a->price;
        if (dv >= 1e9) sprintf(vs, "%.1fB", dv / 1e9);
        else if (dv >= 1e6) sprintf(vs, "%.1fM", dv / 1e6);
        else sprintf(vs, "%.0fK", dv / 1e3);
        float pos = G.ppos[i];
        if (pos) fmt_qty(ps, a, pos); else strcpy(ps, "");
        gfx_text(1, row, a->tk, asset_color(a), bg);
        pr[9] = 0; ch[7] = 0; m20[7] = 0; vs[6] = 0; ps[7] = 0;   /* never spill into the next column */
        int td = sel ? 0 : tick_dir(i);
        if (td) gfx_fill(7 * CW, ROWY(row) + 1, 8 * CW + 2, CH - 2, td > 0 ? C_UPBG : C_DNBG);
        gfx_textf(6, row, td > 0 ? C_UP : td < 0 ? C_DN : C_FG, td ? -1 : bg, "%9s", pr);
        gfx_textf(16, row, pct_color(dc), bg, "%7s", ch);
        gfx_textf(24, row, pct_color(ret_days(a, 20)), bg, "%7s", m20);
        gfx_textf(32, row, C_DIM, bg, "%6s", vs);
        gfx_textf(39, row, pos < 0 ? C_DN : C_HI, bg, "%7s", ps);
        spark(48 * CW + 2, ROWY(row) + 2, 30, CH - 4, a);
    }
    if (CFG.mview == 1) {           /* prices: today's open, high, low and the quotes */
        static const char *H[5] = { "OPEN", "HIGH", "LOW", "BID", "ASK" };
        for (int c = 0; c < 5; c++) gfx_text(10 + 9 * c, 3, H[c], C_DIM, C_PANEL);
        for (int r = 0; r < LIST_ROWS && U.mscroll + r < n; r++) {
            int i = list[U.mscroll + r]; const Asset *a = &G.a[i];
            int row = LIST_TOP + r, sel = U.mscroll + r == U.msel, bg = sel ? C_SEL : -1;
            if (sel) hl_row(row, C_SEL);
            tick_cell(row, i, sel);
            float v[5] = { a->open, a->hi, a->lo, bid_of(a), ask_of(a) };
            gfx_text(1, row, a->tk, asset_color(a), bg);
            for (int c = 0; c < 5; c++) {
                char b[16]; short_num(b, v[c]);
                int col = c < 3 ? (v[c] > a->prev_close ? C_UP : v[c] < a->prev_close ? C_DN : C_FG) : C_FG;
                gfx_textf(6 + 9 * c, row, col, bg, "%8s", b);
            }
        }
    }
    if (CFG.mview == 2) {           /* value: size, valuation, income, range, your profit */
        gfx_text(10, 3, "CAP", C_DIM, C_PANEL);
        gfx_text(15, 3, "P/E", C_DIM, C_PANEL);
        gfx_text(21, 3, "YLD", C_DIM, C_PANEL);
        gfx_text(27, 3, "52D LOW-HIGH", C_DIM, C_PANEL);
        gfx_text(47, 3, "P&L", C_DIM, C_PANEL);
        for (int r = 0; r < LIST_ROWS && U.mscroll + r < n; r++) {
            int i = list[U.mscroll + r]; const Asset *a = &G.a[i];
            int row = LIST_TOP + r, sel = U.mscroll + r == U.msel, bg = sel ? C_SEL : -1;
            if (sel) hl_row(row, C_SEL);
            tick_cell(row, i, sel);
            char cap[16] = "-", pe[16] = "-", yl[16] = "-", lo[16], hi[16], pl[16] = "";
            double c = a->etf || a->bond ? 0 : a->crypto ? (double)a->price * a->supply * 1e6 : (double)a->price * a->shares * 1e6;
            if (c > 0) short_money(cap, c);
            if (is_stock(a)) {
                float ttm = a->last_eps * 4;
                if (ttm > 0) { float q = a->price / ttm; sprintf(pe, q >= 999 ? ">999" : "%.0f", q); } else strcpy(pe, "loss");
                float y = a->payout > 0 && a->last_eps > 0 ? ttm * a->payout / a->price : 0;
                sprintf(yl, "%.1f%%", y * 100);
            } else if (a->bond) sprintf(yl, "%.1f%%", bond_yield(a) * 100);
            float l, h; range_days(a, 52, &l, &h);
            short_num(lo, l); short_num(hi, h);
            float pos = G.ppos[i], pnl = 0;
            if (pos) { pnl = (a->price - G.pavg[i]) * pos; short_money(pl, pnl < 0 ? -pnl : pnl);
                       memmove(pl + 1, pl, strlen(pl) + 1); pl[0] = pnl < 0 ? '-' : '+'; }
            cap[7] = pe[4] = yl[5] = lo[8] = hi[8] = pl[8] = 0;
            /* where today's price sits in the range, 0 = at the low */
            float at = h > l ? (a->price - l) / (h - l) : 0.5f;
            gfx_text(1, row, a->tk, asset_color(a), bg);
            gfx_textf(6, row, C_FG, bg, "%7s", cap);
            gfx_textf(14, row, C_FG, bg, "%4s", pe);
            gfx_textf(19, row, C_FG, bg, "%5s", yl);
            gfx_textf(25, row, at < 0.1f ? C_DN : C_DIM, bg, "%8s", lo);
            gfx_textf(34, row, at > 0.9f ? C_UP : C_DIM, bg, "%-8s", hi);
            gfx_text(33, row, "-", C_DIM, bg);
            gfx_textf(43, row, pnl < 0 ? C_DN : pnl > 0 ? C_UP : C_DIM, bg, "%9s", pl);
        }
    }
    if (CFG.mview == 3) {           /* big text: ticker, price and day change at double size */
        gfx_text(24, 3, "PRICE", C_DIM, C_PANEL);
        gfx_text(43, 3, "DAY%", C_DIM, C_PANEL);
        for (int r = 0; r < BIG_ROWS && U.mscroll + r < n; r++) {
            int i = list[U.mscroll + r]; const Asset *a = &G.a[i];
            int y = ROWY(LIST_TOP) + r * 2 * CH, sel = U.mscroll + r == U.msel;
            if (sel) gfx_rows(LIST_TOP + 2 * r, 2, C_SEL);
            char pr[16], ch[12];
            float dc = a->price / a->prev_close - 1;
            short_num(pr, a->price); fmt_pct(ch, dc);
            pr[9] = 0; ch[7] = 0;
            char line[16];
            big_text(0, y, a->tk, asset_color(a));
            sprintf(line, "%9s", pr); big_text(6 * 2 * CW - CW, y, line, C_FG);
            sprintf(line, "%7s", ch); big_text(16 * 2 * CW + CW, y, line, pct_color(dc));
        }
    }
    if (n == 0) gfx_text(2, LIST_TOP + 1, U.filter == F_WATCH ? "Watchlist empty: press W on an asset." : "Nothing here.", C_DIM, -1);
    gfx_textf(0, R_END - 1, C_DIM, -1, "%d/%d", n ? U.msel + 1 : 0, n);
}

int key_market(int k) {
    int *list = alist;
    int n = visible_assets(list);
    int side;
    if (nav(k, &U.msel, n)) return 1;
    if (k == K_ENTER || k == K_RIGHT) { if (n) ui_goto_asset(list[U.msel]); return 1; }
    if (k == 't' || k == 'T') {
        U.filter = (U.filter + 1) % NUM_F;
        if (U.filter == F_CRYPTO && !CFG.f_crypto) U.filter++;
        if (U.filter == F_BONDS && !CFG.f_bonds) U.filter++;
        if (U.filter == F_ETFS && !CFG.f_etfs) U.filter++;
        U.msel = U.mscroll = 0; return 1;
    }
    if (k == 'q' || k == 'Q') { U.screen = SCR_HEAT; return 1; }
    if (k == 'v' || k == 'V') {
        static const char *NM[4] = { "Compact", "Prices", "Value", "Big text" };
        CFG.mview = (CFG.mview + 1) % 4; U.mscroll = U.msel;
        ui_msg(C_DIM, "View: %s  (V for the next)", NM[CFG.mview]); return 1;
    }
    if (k == 'o' || k == 'O') {   /* each sort runs high-to-low, then low-to-high */
        if (U.sort != SORT_LIST && !U.sort_rev) U.sort_rev = 1;
        else { U.sort_rev = 0; U.sort = (U.sort + 1) % NUM_SORT; }
        return 1;
    }
    if ((k == 'w' || k == 'W') && n) {
        int ai = list[U.msel], found = -1;
        for (int j = 0; j < G.nwatch; j++) if (G.watch[j] == ai) found = j;
        if (found >= 0) { G.watch[found] = G.watch[--G.nwatch]; ui_msg(C_DIM, "%s removed from watchlist", G.a[ai].tk); }
        else if (G.nwatch < MAX_WATCH) { G.watch[G.nwatch++] = ai; ui_msg(C_DIM, "%s added to watchlist", G.a[ai].tk); }
        return 1;
    }
    if (n && is_trade_key(k, &side)) { ticket_open(list[U.msel], side); return 1; }
    return 0;
}

/* ================= 2: asset ================= */
static const int RANGES[4] = { 30, 90, 180, 365 };

void book_side(int col, int row, int ai, int asks) {
    const Asset *a = &G.a[ai];
    float L = lvl_size(a), st = lvl_step(a);
    float touch = asks ? ask_of(a) : bid_of(a);
    float tick = tick_round(a, touch * 1.0001f) - tick_round(a, touch);
    if (tick <= 0) tick = touch * 0.0001f;
    float inc = touch * st;
    if (inc < tick) inc = tick;
    float per = L * inc / (touch * st);
    for (int lv = 0; lv < 4; lv++) {
        float p = asks ? touch + inc * lv : touch - inc * lv;
        float size = a->stable ? a->adv / 50 : per;
        float mine = 0;
        /* resting orders that sit in this level */
        for (int i = 0; i < MAX_ORDERS; i++) {
            const Order *o = &G.ord[i];
            if (!o->active || o->asset != ai || o->type != OT_LIMIT) continue;
            int ob = o->side == SIDE_BUY || o->side == SIDE_COVER;
            if (ob == asks) continue;
            float lo = asks ? p : p - inc, hi = asks ? p + inc : p;
            if (o->price >= lo && o->price < hi) { size += o->qty; if (o->owner == 0) mine += o->qty; }
        }
        char ps[16], qs[16];
        fmt_price(ps, tick_round(a, p));
        fmt_qty(qs, a, size);
        int r = asks ? row + 4 - lv : row + 5 + lv;
        gfx_textf(col, r, asks ? C_DN : C_UP, -1, "%10s", ps);
        gfx_textf(col + 11, r, mine > 0 ? C_HI : C_DIM, -1, "%9s%s", qs, mine > 0 ? "*" : "");
    }
}

static const int RANGES[4];
/* ================= 2: one asset, wide ================= */
static void scr_asset_wide(void) {
    int ai = U.cur;
    const Asset *a = &G.a[ai];
    char b1[24], b2[24], b3[24];
    int L = COLS - 50;                       /* the chart side; the right side is 49 wide */
    gfx_text(0, 2, a->tk, a->crypto ? C_CYAN : C_HI, -1);
    gfx_textf(6, 2, C_FG, -1, "%s", a->name);
    if (a->etf) gfx_textf(30, 2, C_DIM, -1, "[%s ETF]", a->etf_sec == 255 ? "Market" : sector_name(a->sector));
    else if (a->bond) gfx_text(30, 2, "[Bond fund]", C_DIM, -1);
    else gfx_textf(30, 2, C_DIM, -1, "[%s]", sector_name(a->sector));
    if (a->delisted) {
        gfx_text(0, 4, "This company is no longer listed.", C_ORANGE, -1);
        gfx_text(0, 5, "A new company will IPO in its place soon.", C_DIM, -1);
        return;
    }
    if (a->distress) gfx_text(L - 12, 2, "DEBT CRISIS", C_BG, C_DN);
    else if (a->halted) gfx_text(L - 7, 2, "HALTED", C_BG, C_ORANGE);
    else if (a->listed_day >= 0 && G.day - a->listed_day < 30) gfx_text(L - 4, 2, "NEW", C_BG, C_HI);
    float dc = a->price / a->prev_close - 1;
    fmt_price(b1, a->price); fmt_pct(b2, dc);
    int td = tick_dir(ai);
    if (td) gfx_fill(0, ROWY(3) + 1, (int)strlen(b1) * CW + 2, CH - 2, td > 0 ? C_UPBG : C_DNBG);
    gfx_text(0, 3, b1, td > 0 ? C_UP : td < 0 ? C_DN : C_FG, -1);
    gfx_text(1 + (int)strlen(b1), 3, b2, pct_color(dc), -1);
    fmt_price(b1, bid_of(a)); fmt_price(b3, ask_of(a));
    gfx_textf(22, 3, C_DIM, -1, "bid %s  ask %s", b1, b3);
    /* the chart: most of the left side */
    int days = RANGES[U.range];
    int chart_rows = R_END - 4 - 12;
    if (chart_rows < 8) chart_rows = 8;
    int candles = U.candles && days <= 90;
    draw_chart(0, ROWY(4), L * CW - 4, chart_rows * CH, ai, days, candles);
    int r = 4 + chart_rows;
    {   char rl[16]; if (days >= 365) snprintf(rl, sizeof rl, "1y"); else snprintf(rl, sizeof rl, "%dd", days);
        gfx_textf(0, r, C_DIM, -1, "O %s   H %s   L %s", (fmt_price(b1, a->open), b1), (fmt_price(b2, a->hi), b2), (fmt_price(b3, a->lo), b3));
        char t[40]; int n = snprintf(t, sizeof t, "%s %s   [ ] range", rl, candles ? "candles" : "line");
        gfx_text(L - 2 - n, r, t, C_DIM, -1); }
    float lo, hi; range_days(a, 250, &lo, &hi);
    fmt_price(b1, lo); fmt_price(b2, hi);
    gfx_textf(0, r + 1, C_DIM, -1, "1y range %s - %s   20d %+.1f%%   1y %+.1f%%", b1, b2, ret_days(a, 20) * 100, ret_days(a, 250) * 100);
    r += 3;
    pane_title(r, 0, L - 1, "NEWS", C_DIM);
    news_for(ai, 1, r + 1, R_END, L - 3);

    /* the right side */
    int c0 = L + 1, w = COLS - c0;
    gfx_fill(L * CW - 1, ROWY(2), 1, ROWY(R_END) - ROWY(2) - 2, C_DARK);
    r = 3;
    pane_title(r, c0, w, a->etf ? "INDEX FUND" : a->bond ? "BOND FUND" : a->crypto ? "NETWORK" : "FUNDAMENTALS", C_DIM);
    fund_lines(ai, c0 + 1, r + 1, r + 11);
    r += 12;
    pane_title(r, c0, w, "ORDER BOOK", C_DIM);
    book_side(c0 + 4, r + 1, ai, 1);
    book_side(c0 + 4, r + 1, ai, 0);
    gfx_fill((c0 + 5) * CW, ROWY(r + 6), 20 * CW, 1, C_DARK);
    r += 11;
    pane_title(r, c0, w, "YOUR POSITION", C_DIM);
    r++;
    float pos = G.ppos[ai];
    if (pos != 0) {
        fmt_qty(b1, a, pos); fmt_price(b2, G.pavg[ai]);
        float pnl = (a->price - G.pavg[ai]) * pos;
        float pp = G.pavg[ai] > 0 ? (a->price / G.pavg[ai] - 1) * (pos > 0 ? 1 : -1) : 0;
        fmt_money(b3, pnl);
        gfx_textf(c0 + 1, r++, C_FG, -1, "%s %s @ %s", pos > 0 ? "LONG" : "SHORT", b1, b2);
        fmt_money(b1, fabs(pos * a->price));
        gfx_textf(c0 + 1, r++, C_FG, -1, "Value %s", b1);
        gfx_textf(c0 + 1, r++, pct_color(pnl), -1, "P&L %s  %+.1f%%", b3, pp * 100);
    } else { gfx_text(c0 + 1, r++, "None.  B buys, S sells,", C_DIM, -1); gfx_text(c0 + 1, r++, "H shorts, W watches.", C_DIM, -1); }
    r++;
    float si = a->short_int / ((a->crypto ? a->supply : a->shares) * 1e6f);
    if (r < R_END) gfx_textf(c0 + 1, r++, C_DIM, -1, "Short interest %.2f%%", si * 100);
    if (r < R_END) gfx_textf(c0 + 1, r++, C_DIM, -1, "Volume today %s", (fmt_qty(b1, a, a->vol_today), b1));
}

void scr_asset(void) {
    if (WIDE) { scr_asset_wide(); return; }
    int ai = U.cur;
    const Asset *a = &G.a[ai];
    char b1[24], b2[24], b3[24];
    gfx_text(0, 2, a->tk, a->crypto ? C_CYAN : C_HI, -1);
    gfx_textf(6, 2, C_FG, -1, "%s", a->name);
    if (a->etf) gfx_textf(29, 2, C_DIM, -1, "[%s ETF]", a->etf_sec == 255 ? "Market" : sector_name(a->sector));
    else if (a->bond) gfx_text(29, 2, "[Bond fund]", C_DIM, -1);
    else gfx_textf(29, 2, C_DIM, -1, "[%s]", sector_name(a->sector));
    if (a->delisted) {
        gfx_text(0, 4, "This company is no longer listed.", C_ORANGE, -1);
        gfx_text(0, 5, "A new company will IPO in its place soon.", C_DIM, -1);
        return;
    }
    if (a->distress) gfx_text(41, 2, "DEBT CRISIS", C_BG, C_DN);
    else if (a->halted) gfx_text(43, 2, "HALTED", C_BG, C_ORANGE);
    else if (a->listed_day >= 0 && G.day - a->listed_day < 30) gfx_text(46, 2, "NEW", C_BG, C_HI);
    float dc = a->price / a->prev_close - 1;
    fmt_price(b1, a->price); fmt_pct(b2, dc);
    int td = tick_dir(ai);
    if (td) gfx_fill(0, ROWY(3) + 1, (int)strlen(b1) * CW + 2, CH - 2, td > 0 ? C_UPBG : C_DNBG);
    gfx_text(0, 3, b1, td > 0 ? C_UP : td < 0 ? C_DN : C_FG, -1);
    gfx_text(1 + (int)strlen(b1), 3, b2, pct_color(dc), -1);
    fmt_price(b1, bid_of(a)); fmt_price(b3, ask_of(a));
    gfx_textf(22, 3, C_DIM, -1, "bid %s  ask %s", b1, b3);

    int days = RANGES[U.range];
    /* upright phone: the spare rows go to a taller chart and the news below */
    int more = TALL ? R_END - 24 : 0, up = more * 3 / 5;
    draw_chart(0, ROWY(4), SCR_W, (8 + up) * CH, ai, days, U.candles && days <= 60);
    if (up) gfx_view(0, up * CH, SCR_W, SCR_H - up * CH);
    gfx_textf(0, 12, C_DIM, -1, "O %s", (fmt_price(b1, a->open), b1));
    gfx_textf(12, 12, C_DIM, -1, "H %s", (fmt_price(b1, a->hi), b1));
    gfx_textf(24, 12, C_DIM, -1, "L %s", (fmt_price(b1, a->lo), b1));
    { char rl[16]; if (days >= 365) snprintf(rl, sizeof rl, "1y"); else snprintf(rl, sizeof rl, "%dd", days);
      gfx_textf(37, 12, C_DIM, -1, "%s %s", rl, U.candles && days <= 60 ? "candle" : "line"); }

    /* fundamentals */
    int r = 13;
    gfx_rows(r, 1, C_PANEL);
    gfx_text(0, r, a->etf ? " INDEX FUND" : a->bond ? " BOND FUND" : a->crypto ? " NETWORK" : " FUNDAMENTALS", C_DIM, C_PANEL);
    gfx_text(31, r, "ORDER BOOK", C_DIM, C_PANEL);
    if (a->etf) {
        /* holdings: count, and the three biggest by weight */
        double cap = 0; int n = 0, top[3] = { -1, -1, -1 };
        for (int i = 0; i < G.nstocks; i++) {
            const Asset *s = &G.a[i];
            if (!etf_holds(a, s)) continue;
            double w = (double)s->price * s->shares; cap += w; n++;
            for (int t = 0; t < 3; t++) if (top[t] < 0 || w > (double)G.a[top[t]].price * G.a[top[t]].shares) {
                for (int u = 2; u > t; u--) top[u] = top[u - 1];
                top[t] = i; break;
            }
        }
        gfx_textf(0, 14, C_FG, -1, "Tracks %s", a->etf_sec == 255 ? "every stock" : sector_name(a->etf_sec));
        gfx_textf(0, 15, C_FG, -1, "Holds %d companies", n);
        for (int t = 0; t < 3; t++) if (top[t] >= 0 && cap > 0)
            gfx_textf(0, 16 + t, C_FG, -1, " %-5s %4.1f%%", G.a[top[t]].tk, 100.0 * G.a[top[t]].price * G.a[top[t]].shares / cap);
        gfx_text(0, 19, "Passes on dividends monthly", C_DIM, -1);
        gfx_textf(0, 20, C_DIM, -1, "Beta %.2f  Vol %.0f%%", a->beta, a->vol * 100);
    } else if (a->bond) {
        static const char *KIND[MAX_BONDS] = { "Government, 2-year", "Government, 10-year", "Corporate high-yield",
                                               "Government, 3-month bills", "Government, 30-year", "Inflation-linked, 10-year",
                                               "Municipal, tax-free" };
        static const char *NOTE[MAX_BONDS] = { "Rates up = price down", "Rates up = price down", "Fears up = price down",
                                               "Barely moves with rates", "Most rate-sensitive", "Inflation adds to value",
                                               "Interest is tax-free" };
        int k = a->sector - SEC_B_GOV2; if (k < 0 || k >= MAX_BONDS) k = 0;
        gfx_text(0, 14, KIND[k], C_FG, -1);
        gfx_textf(0, 15, C_FG, -1, "Yield %.2f%%", bond_yield(a) * 100);
        gfx_textf(0, 16, C_FG, -1, "Duration %.1f yrs", bond_duration(a));
        gfx_textf(0, 17, C_FG, -1, "Policy rate %.2f%%", G.m.rate * 100);
        gfx_textf(0, 18, G.m.y10 < G.m.y2 ? C_DN : C_FG, -1, "Curve 10y-2y %+.2f%%", (G.m.y10 - G.m.y2) * 100);
        gfx_text(0, 19, "Pays interest monthly", C_DIM, -1);
        gfx_textf(0, 20, C_DIM, -1, "%s", NOTE[k]);
    } else if (!a->crypto) {
        double cap = (double)a->price * a->shares * 1e6;
        float ttm = a->last_eps * 4;
        fmt_money(b1, cap);
        gfx_textf(0, 14, C_FG, -1, "Cap %s", b1);
        if (ttm > 0) gfx_textf(0, 15, C_FG, -1, "P/E %.1f", a->price / ttm); else gfx_text(0, 15, "P/E  n/a (loss)", C_FG, -1);
        gfx_textf(0, 16, C_FG, -1, "EPS q %.2f est %.2f", a->last_eps, a->est_eps);
        gfx_textf(0, 17, C_FG, -1, "Rev %.0fM  gr %+.0f%%", a->revenue, a->growth * 100);
        gfx_textf(0, 18, C_FG, -1, "Margin %.1f%%  Debt %.0fM", a->margin * 100, a->debt);
        float y = a->payout > 0 && a->last_eps > 0 ? a->last_eps * 4 * a->payout / a->price : 0;
        int nd = EARN_PERIOD - ((G.day + a->earn_off) % EARN_PERIOD);
        if (nd == EARN_PERIOD) nd = 0;
        if (CFG.f_earnings) gfx_textf(0, 19, C_FG, -1, "Yield %.1f%%  Earn %dd", y * 100, nd);
        else gfx_textf(0, 19, C_FG, -1, "Yield %.1f%%", y * 100);
        gfx_textf(0, 20, C_DIM, -1, "Beta %.2f  Vol %.0f%%", a->beta, a->vol * 100);
    } else {
        double cap = (double)a->price * a->supply * 1e6;
        fmt_money(b1, cap);
        gfx_textf(0, 14, C_FG, -1, "Cap %s", b1);
        gfx_textf(0, 15, C_FG, -1, "Supply %.1fM", a->supply);
        gfx_textf(0, 16, C_FG, -1, "Inflation %.1f%%/yr", a->inflation * 100);
        gfx_textf(0, 17, C_FG, -1, "Adoption gr %+.0f%%", a->growth * 100);
        gfx_textf(0, 18, C_FG, -1, "Cycle %s %+.2f", G.m.c_bull ? "bull" : "bear", G.m.c_sent);
        gfx_textf(0, 20, C_DIM, -1, "Beta %.2f  Vol %.0f%%", a->beta, a->vol * 100);
        if (a->stable) { if (a->peg < -0.005f) gfx_textf(0, 19, C_DN, -1, "DEPEGGED %+.1f%%", a->peg * 100); else gfx_text(0, 19, "Pegged to $1.00", C_DIM, -1); }
    }
    if (G.reveal) { fmt_price(b1, a->fair); gfx_textf(0, 21, C_MAG, -1, "Fair %s (revealed)", b1); }
    book_side(27, 13, ai, 1);
    book_side(27, 13, ai, 0);
    gfx_fill(28 * CW, ROWY(18), 24 * CW, 1, C_DARK);

    /* position */
    float pos = G.ppos[ai];
    gfx_rows(22, 1, pos ? C_PANEL : C_BG);
    if (pos != 0) {
        fmt_qty(b1, a, pos); fmt_price(b2, G.pavg[ai]);
        float pnl = (a->price - G.pavg[ai]) * pos;
        float pp = G.pavg[ai] > 0 ? (a->price / G.pavg[ai] - 1) * (pos > 0 ? 1 : -1) : 0;
        fmt_money(b3, pnl);
        gfx_textf(0, 22, C_FG, C_PANEL, "%s %s @ %s", pos > 0 ? "LONG" : "SHORT", b1, b2);
        gfx_textf(30, 22, pct_color(pnl), C_PANEL, "%s %+.1f%%", b3, pp * 100);
    } else gfx_text(0, 22, "No position", C_DIM, -1);
    float si = a->short_int / ((a->crypto ? a->supply : a->shares) * 1e6f);
    gfx_textf(0, 23, C_DIM, -1, "Short int %.2f%%  Vol %s", si * 100, (fmt_qty(b1, a, a->vol_today), b1));
    if (up) {
        gfx_view_end();
        pane_title(24 + up, 0, COLS, "NEWS", C_DIM);
        news_for(ai, 1, 25 + up, R_END, COLS - 1);
    }
}

int key_asset(int k) {
    int side;
    if (k == K_LEFT || k == ',' || k == '<') { step_asset(-1, 0); return 1; }
    if (k == K_RIGHT || k == '>') { step_asset(1, 0); return 1; }
    if (k == 'g' || k == 'G') { U.screen = SCR_CHART; U.ch_cursor = 0; return 1; }
    if (k == 'o' || k == 'O') {
        if (!CFG.f_options) { ui_msg(C_DIM, "Options are off in Settings"); return 1; }
        if (!is_stock(&G.a[U.cur])) { ui_msg(C_DIM, "Options trade on stocks only"); return 1; }
        U.screen = SCR_OPTIONS; U.op_row = 3; U.op_qty = 1; U.op_typed = 0; return 1;
    }
    if (k == '[') { if (U.range > 0) U.range--; return 1; }
    if (k == ']') { if (U.range < 3) U.range++; return 1; }
    if (k == 'v' || k == 'V') { U.candles = !U.candles; return 1; }
    if (k == 'a' || k == 'A') {
        U.cmd_on = 1;
        snprintf(U.cmd, sizeof U.cmd, "alert %s >", G.a[U.cur].tk);
        U.cmd_len = (int)strlen(U.cmd);
        return 1;
    }
    if (k == 'w' || k == 'W') {
        for (int j = 0; j < G.nwatch; j++) if (G.watch[j] == U.cur) { G.watch[j] = G.watch[--G.nwatch]; ui_msg(C_DIM, "Removed from watchlist"); return 1; }
        if (G.nwatch < MAX_WATCH) { G.watch[G.nwatch++] = U.cur; ui_msg(C_DIM, "Added to watchlist"); }
        return 1;
    }
    if (k == 'n' || k == 'N') { U.nfilter = 1; U.nscroll = 0; U.screen = SCR_NEWS; return 1; }
    if (is_trade_key(k, &side)) { ticket_open(U.cur, side); return 1; }
    return 0;
}

/* ================= 3: portfolio ================= */
/* stock positions, then option positions coded as 1000 + slot */
static int my_positions(int *out) {
    int n = 0;
    for (int i = 0; i < G.nassets; i++) if (G.ppos[i] != 0) out[n++] = i;
    for (int i = 0; i < MAX_OPTS; i++) if (G.opt[i].active) out[n++] = 1000 + i;
    return n;
}

/* risk view of the portfolio: beta, mix, drawdown, Sharpe and a rate shock */
static void port_analytics(void) {
    const Account *me = &G.acc[0];
    double eq = equity_of(0);
    if (!(eq > 0)) eq = 1;
    static double mix[NUM_STOCK_SECTORS + 4];   /* sectors, total market, bonds, crypto, options */
    for (int k = 0; k < NUM_STOCK_SECTORS + 4; k++) mix[k] = 0;
    double beta = 0, cbeta = 0, shock = 0, gross = 0;
    for (int i = 0; i < G.nassets; i++) {
        if (G.ppos[i] == 0) continue;
        const Asset *a = &G.a[i];
        double v = G.ppos[i] * a->price;
        gross += fabs(v);
        if (a->crypto) { cbeta += v * a->beta; mix[NUM_STOCK_SECTORS + 2] += v; continue; }
        beta += v * a->beta;
        shock += v * rate_shock(i, 0.01f);
        if (a->bond) mix[NUM_STOCK_SECTORS + 1] += v;
        else if (a->etf && a->etf_sec == 255) mix[NUM_STOCK_SECTORS] += v;
        else mix[a->sector < NUM_STOCK_SECTORS ? a->sector : 0] += v;
    }
    double ov = opt_value(); mix[NUM_STOCK_SECTORS + 3] = ov;
    /* drawdown and Sharpe from the daily equity history */
    int n = G.hist_n; double peak = 0, mdd = 0, sum = 0, sq = 0; int nr = 0;
    for (int k = 0; k < n; k++) {
        int idx = (G.hist_pos - n + k + HIST * 4) % HIST;
        double e = G.eq_hist[idx];
        if (e > peak) peak = e;
        if (peak > 0 && 1 - e / peak > mdd) mdd = 1 - e / peak;
        if (k) {
            double pe = G.eq_hist[(idx - 1 + HIST) % HIST];
            if (pe > 0) { double r = e / pe - 1; sum += r; sq += r * r; nr++; }
        }
    }
    double mean = nr ? sum / nr : 0, sd = nr > 1 ? sqrt(fmax(sq / nr - mean * mean, 0)) : 0;
    double sharpe = sd > 1e-9 ? (mean - G.m.rate / DAYS_PER_YEAR) / sd * sqrt((double)DAYS_PER_YEAR) : 0;

    char b[24];
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " ANALYTICS", C_DIM, C_PANEL);
    gfx_textf(26, 7, C_DIM, C_PANEL, "A: back to positions");
    gfx_textf(0, 8, C_FG, -1, "Stock beta  %5.2f", beta / eq);
    gfx_textf(26, 8, C_FG, -1, "Crypto beta %5.2f", cbeta / eq);
    gfx_textf(0, 9, C_FG, -1, "Gross exp. %5.0f%%", gross / eq * 100);
    gfx_textf(26, 9, C_FG, -1, "Bonds      %5.1f%%", mix[NUM_STOCK_SECTORS + 1] / eq * 100);
    gfx_textf(0, 10, mdd > 0.2 ? C_DN : C_FG, -1, "Max drawdown %4.1f%%", mdd * 100);
    gfx_textf(26, 10, sharpe < 0 ? C_DN : C_FG, -1, "Sharpe     %5.2f", sharpe);
    fmt_money(b, shock);
    gfx_textf(0, 11, pct_color((float)shock), -1, "If rates rise 1%%: %s (%+.1f%%)", b, shock / eq * 100);
    fmt_money(b, -0.1 * beta);
    gfx_textf(0, 12, pct_color((float)-beta), -1, "If stocks fall 10%%: %s (%+.1f%%)", b, -10 * beta / eq);
    /* mix: the six largest pieces */
    gfx_text(0, 13, "Mix (share of equity)", C_DIM, -1);
    static const char *extra[4] = { "Total market", "Bonds", "Crypto", "Options" };
    int used[NUM_STOCK_SECTORS + 4] = { 0 };
    for (int r = 0; r < 6; r++) {
        int best = -1;
        for (int k = 0; k < NUM_STOCK_SECTORS + 4; k++) if (!used[k] && mix[k] != 0 && (best < 0 || fabs(mix[k]) > fabs(mix[best]))) best = k;
        if (best < 0) { if (!r) gfx_text(1, 14, "All cash.", C_DIM, -1); break; }
        used[best] = 1;
        float f = (float)(mix[best] / eq);
        int row = 14 + r % 3, col = r < 3 ? 1 : 27;
        gfx_textf(col, row, C_FG, -1, "%-12s", best < NUM_STOCK_SECTORS ? sector_name(best) : extra[best - NUM_STOCK_SECTORS]);
        gfx_textf(col + 13, row, f < 0 ? C_DN : C_FG, -1, "%5.1f%%", f * 100);
    }
    fmt_money(b, me->cash);
    gfx_textf(1, 17, C_DIM, -1, "Cash %s (%.0f%%)", b, me->cash / eq * 100);
    gfx_textf(1, 18, C_DIM, -1, "Based on %d days of history", n);
    if (!WIDE) return;
    /* a big screen: the whole mix, with bars */
    int c0 = 56;
    gfx_fill((c0 - 1) * CW, ROWY(8), 1, ROWY(19) - ROWY(8), C_DARK);
    gfx_text(c0 + 1, 8, "EVERY PIECE, SHARE OF NET WORTH", C_DIM, -1);
    int row = 9, col = c0 + 1, bw = (COLS - c0 - 4) / 2 - 24; if (bw < 4) bw = 4;
    int any = 0;
    for (int r = 0; r < NUM_STOCK_SECTORS + 4; r++) {
        int best = -1;
        for (int k = 0; k < NUM_STOCK_SECTORS + 4; k++) if (used[k] < 2 && mix[k] != 0 && (best < 0 || fabs(mix[k]) > fabs(mix[best]))) best = k;
        if (best < 0) break;
        used[best] = 2; any = 1;
        if (row > 18) { if (col > c0 + 1) break; row = 9; col = c0 + 1 + (COLS - c0) / 2; }
        float f = (float)(mix[best] / eq);
        gfx_textf(col, row, C_FG, -1, "%-13s", best < NUM_STOCK_SECTORS ? sector_name(best) : extra[best - NUM_STOCK_SECTORS]);
        gfx_textf(col + 14, row, f < 0 ? C_DN : C_FG, -1, "%7.1f%%", f * 100);
        int bl = (int)(fabsf(f) * bw * CW); if (bl > bw * CW) bl = bw * CW;
        gfx_fill((col + 23) * CW, ROWY(row) + 3, bw * CW, CH - 6, C_DARK);
        if (bl > 0) gfx_fill((col + 23) * CW, ROWY(row) + 3, bl, CH - 6, f < 0 ? C_DN : C_HI);
        row++;
    }
    if (!any) gfx_text(c0 + 1, 9, "All cash.", C_DIM, -1);
}

/* a return that stays readable: +12.3%, +1,234%, then x52 */
static void ret_txt(char *o, double r) {
    if (r >= 9.995) sprintf(o, "x%.0f", r + 1);
    else if (fabs(r) >= 0.9995) sprintf(o, "%+.0f%%", r * 100);
    else sprintf(o, "%+.1f%%", r * 100);
}
static void kmoney(char *o, double v) {   /* $9.97M, -$21.7K */
    double a = fabs(v); const char *sg = v < 0 ? "-" : "";
    if (a >= 1e9) sprintf(o, "%s$%.2fB", sg, a / 1e9);
    else if (a >= 1e6) sprintf(o, "%s$%.2fM", sg, a / 1e6);
    else if (a >= 1e4) sprintf(o, "%s$%.1fK", sg, a / 1e3);
    else sprintf(o, "%s$%.0f", sg, a);
}

void scr_port(void) {
    const Account *me = &G.acc[0];
    char b[24], c[24];
    double eq = equity_of(0), lv = long_value(0), sv = short_value(0);
    double day = eq - me->eq_prev, dep = bank_deposits(), debt = bank_debt();

    /* net worth and how it has done */
    fmt_money(b, eq);
    gfx_text(1, 2, "NET WORTH", C_DIM, -1);
    gfx_text(11, 2, b, C_HI, -1);
    double trr = eq / G.start_cash - 1; ret_txt(c, trr);
    gfx_textf(COLS - 1 - 18, 2, C_DIM, -1, "since start");
    gfx_textf(COLS - 1 - 6, 2, pct_color((float)trr), -1, "%6s", c);

    /* where the money is: cash, holdings, the bank, shorts */
    double cash = me->cash > 0 ? me->cash : 0;
    double part[4] = { cash, lv, dep, sv };
    static const int pc[4] = { C_FG, C_UP, C_CYAN, C_DN };
    static const char *pn[4] = { "cash", "long", "bank", "short" };
    double tot = part[0] + part[1] + part[2] + part[3];
    {
        int x = CW, y = ROWY(3) + 3, w = (COLS - 2) * CW;
        gfx_fill(x, y, w, CH - 6, C_DARK);
        if (tot > 0) for (int i = 0, at = 0; i < 4; i++) {
            int pw = (int)(w * part[i] / tot + 0.5);
            if (i == 3) pw = w - at;
            if (pw > 0 && part[i] > 0) gfx_fill(x + at, y, pw, CH - 6, pc[i]);
            at += pw;
        }
    }
    for (int i = 0, col = 1; i < 4; i++) {
        kmoney(b, i == 0 ? me->cash : part[i]);
        int need = (int)strlen(pn[i]) + (int)strlen(b) + 3;      /* the box, the name, the amount, a gap */

        gfx_fill(col * CW, ROWY(4) + 3, 5, 5, pc[i]);
        gfx_text(col + 1, 4, pn[i], C_DIM, -1);
        gfx_text(col + 1 + (int)strlen(pn[i]) + 1, 4, b, part[i] > 0 || (i == 0 && me->cash < 0) ? (i == 0 && me->cash < 0 ? C_DN : C_FG) : C_DARK, -1);
        col += need > 13 ? need + (WIDE ? 3 : 0) : WIDE ? 18 : 13;   /* never over the next one */
    }

    /* the numbers, on a fixed grid: three columns of label + value */
#define KV(col, row, label, val, c) do { gfx_text(col, row, label, C_DIM, -1); gfx_text((col) + 6, row, val, c, -1); } while (0)
    kmoney(b, day); KV(1, 5, "today", b, pct_color((float)day));
    kmoney(b, me->realized); KV(19, 5, "real.", b, pct_color((float)me->realized));
    kmoney(b, me->fees); KV(37, 5, "fees", b, C_DIM);
    kmoney(b, free_cash(0)); KV(1, 6, "free", b, C_FG);
    if (sv > 0) {
        float ml = (float)(eq / sv);
        if (ml >= 2) strcpy(b, "OK"); else snprintf(b, sizeof b, "%.0f%%", ml * 100);
        KV(19, 6, "mrgn", b, ml < 0.45f ? C_DN : ml < 0.8f ? C_ORANGE : C_FG);
    } else {
        float dd = (float)(eq / G.peak_eq - 1);
        snprintf(b, sizeof b, "%.1f%%", dd * 100); KV(19, 6, "drawd", b, dd < -0.2f ? C_DN : C_DIM);
    }
    if (debt > 0) { kmoney(b, debt); KV(37, 6, "owe", b, C_ORANGE); }
    else { double rr = eq / G.start_cash / price_level() - 1; ret_txt(b, rr); KV(37, 6, "real", b, pct_color((float)rr)); }
#undef KV
    int *list = alist;
    if (U.port_an == 2) { port_review(); return; }
    if (U.port_an) {
        port_analytics();
        int days = WIDE ? DAYS_PER_YEAR : 120;
        gfx_rows(19, 1, C_PANEL); gfx_textf(1, 19, C_DIM, C_PANEL, "NET WORTH  %s", WIDE ? "the last year" : "120 days");
        draw_series(0, ROWY(20), SCR_W, (R_END - 20) * CH - 2, NULL, G.eq_hist, days, C_HI);
        return;
    }
    int n = my_positions(list);
    /* the grid: holdings from row 8, the net-worth chart below them; on a
     * wide screen the selected holding's details on the right */
    int pane = COLS >= 140 && n > 0;
    int lw = pane ? COLS - 54 : COLS;
    int chr = (R_END - 8) / 3; if (chr < 4) chr = 4;
    int tr = R_END - chr - 1;              /* the chart's title row: 19 on the PicoCalc */
    hl_span(7, 0, lw, C_PANEL);
    gfx_text(0, 7, " HOLDING    QTY       AVG      LAST     VALUE   P&L%", C_DIM, -1);
    if (WIDE) gfx_text(53, 7, "   DAY%      P&L $  WEIGHT  NAME", C_DIM, -1);
    int rows = tr - 8;
    static int scroll;
    scroll_fix(&U.psel, &scroll, n, rows);
    for (int r = 0; r < rows && scroll + r < n; r++) {
        int i = list[scroll + r];
        int row = 8 + r, sel = scroll + r == U.psel, bg = sel ? C_SEL : -1;
        if (sel) hl_span(row, 0, lw, C_SEL);
        if (sel) bg = -1;
        char q[16], av[16], la[16], v[16];
        if (i >= 1000) {
            const OptPos *o = &G.opt[i - 1000]; const Asset *oa = &G.a[o->asset];
            float bid = opt_bid(o->asset, o->call, o->strike, o->expiry);
            double val = (double)bid * o->qty * OPT_MULT;
            fmt_price(la, o->strike);
            gfx_textf(1, row, C_FG, bg, "%s", oa->tk);
            gfx_textf(6, row, o->call ? C_UP : C_DN, bg, "%s%c %dd", la, o->call ? 'C' : 'P', o->expiry - G.day);
            gfx_textf(17, row, C_FG, bg, "%4.0f", o->qty);
            gfx_textf(22, row, C_DIM, bg, "%7.2f", o->cost);
            gfx_textf(30, row, C_FG, bg, "%7.2f", bid);
            if (fabs(val) >= 1e6) sprintf(v, "%.2fM", val / 1e6); else sprintf(v, "%.0f", val);
            gfx_textf(37, row, C_FG, bg, "%8s", v);
            float pp = o->cost > 0 ? bid / o->cost - 1 : 0;
            gfx_textf(46, row, pct_color(pp), bg, "%+6.1f", pp * 100);
            continue;
        }
        const Asset *a = &G.a[i];
        fmt_qty(q, a, G.ppos[i]); fmt_price(av, G.pavg[i]); fmt_price(la, a->price);
        double val = (double)G.ppos[i] * a->price;
        if (fabs(val) >= 1e6) sprintf(v, "%.2fM", val / 1e6);
        else { fmt_money(v, val); char *dot = strrchr(v, '.'); if (dot) *dot = 0; }
        float pp = G.pavg[i] > 0 ? (a->price / G.pavg[i] - 1) * (G.ppos[i] > 0 ? 1 : -1) : 0;
        gfx_text(1, row, a->tk, asset_color(a), bg);
        gfx_textf(6, row, G.ppos[i] < 0 ? C_DN : C_FG, bg, "%9s", q);
        gfx_textf(16, row, C_DIM, bg, "%9s", av);
        gfx_textf(26, row, C_FG, bg, "%9s", la);
        gfx_textf(36, row, C_FG, bg, "%9s", v);
        gfx_textf(46, row, pct_color(pp), bg, "%+6.1f", pp * 100);
        if (WIDE) {
            float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
            double pnl = (a->price - G.pavg[i]) * G.ppos[i];
            gfx_textf(54, row, pct_color(dc), -1, "%+6.2f%%", dc * 100);
            kmoney(v, pnl); gfx_textf(62, row, pct_color((float)pnl), -1, "%10s", v);
            double gross = long_value(0) + short_value(0);
            gfx_textf(74, row, C_DIM, -1, "%5.1f%%", gross > 0 ? fabs((double)G.ppos[i] * a->price) / gross * 100 : 0.0);
            if (lw > 84) gfx_textf(82, row, C_DIM, -1, "%.*s", lw - 83, a->name);
        }
    }
    if (!n) {
        gfx_text(1, 9, "No positions.", C_DIM, -1);
        gfx_text(1, 10, "1", C_HI, -1); gfx_text(3, 10, "market, pick one,", C_DIM, -1);
        gfx_text(21, 10, "B", C_HI, -1); gfx_text(23, 10, "to buy", C_DIM, -1);
    } else gfx_textf(lw - 12, tr - 1, C_DARK, -1, "%d position%s", n, n == 1 ? "" : "s");
    int days = WIDE ? 365 : 120;
    hl_span(tr, 0, lw, C_PANEL);
    gfx_text(1, tr, "NET WORTH", C_DIM, -1);
    gfx_text(11, tr, WIDE ? "the last year" : "120 days", C_DARK, -1);
    {
        double hi = 0, lo = 0; int got = 0;
        for (int i = 0; i < days && i < HIST; i++) {
            double v = G.eq_hist[(G.hist_pos - 1 - i + HIST * 4) % HIST];
            if (v <= 0) continue;
            if (!got || v > hi) hi = v;
            if (!got || v < lo) lo = v;
            got = 1;
        }
        if (got) {
            kmoney(b, hi); kmoney(c, lo);
            int hx = WIDE ? lw - 30 : 25;
            gfx_textf(hx, tr, C_DIM, -1, "high"); gfx_text(hx + 5, tr, b, C_UP, -1);
            gfx_textf(hx + 14, tr, C_DIM, -1, "low");  gfx_text(hx + 18, tr, c, C_DN, -1);
        }
    }
    draw_series(0, ROWY(tr + 1), lw * CW - 4, chr * CH - 2, NULL, G.eq_hist, days, C_HI);
    if (pane) {
        int sel = list[U.psel];
        gfx_fill(lw * CW + 2, ROWY(7), 1, ROWY(R_END) - ROWY(7) - 2, C_DARK);
        if (sel < 1000) detail_pane(sel, lw + 1, 7, R_END);
        else { const OptPos *o = &G.opt[sel - 1000]; detail_pane(o->asset, lw + 1, 7, R_END); }
    }
}

int key_port(int k) {
    int *list = alist;
    int n = my_positions(list);
    int side;
    if (k == 'a' || k == 'A') { U.port_an = U.port_an == 1 ? 0 : 1; return 1; }
    if (k == 'r' || k == 'R') { U.port_an = U.port_an == 2 ? 0 : 2; return 1; }
    if (U.port_an) return 0;
    if (nav(k, &U.psel, n)) return 1;
    if (!n) return 0;
    int ai = list[U.psel < n ? U.psel : 0];
    if (ai >= 1000) {
        int oi = ai - 1000;
        if (k == 'x' || k == 'X') {
            char err[64];
            if (opt_sell(oi, G.opt[oi].qty, err, sizeof err)) { ui_msg(C_UP, "%s", EV.msg); EV.msg[0] = 0; }
            else { ui_msg(C_DN, "%s", err); game_sfx(SFX_ERROR); }
            return 1;
        }
        if (k == K_ENTER) { U.cur = G.opt[oi].asset; U.screen = SCR_OPTIONS; U.op_qty = 1; U.op_typed = 0; return 1; }
        return 0;
    }
    if (k == K_ENTER) { ui_goto_asset(ai); return 1; }
    if (k == 'x' || k == 'X') {
        char line[32]; snprintf(line, sizeof line, "close %s", G.a[ai].tk);
        run_command(line);
        return 1;
    }
    if (is_trade_key(k, &side)) { ticket_open(ai, side); return 1; }
    return 0;
}

/* ================= 4: news ================= */
void scr_news(void) {
    static int idx[MAX_NEWS]; int n = 0;
    for (int k = 0; k < G.news_n; k++) {
        int i = (G.news_head - 1 - k + MAX_NEWS * 2) % MAX_NEWS;
        if (U.nfilter && G.news[i].asset != U.cur) continue;
        if (!CFG.f_crypto && ((G.news[i].asset < G.nassets && G.a[G.news[i].asset].crypto) || !strncmp(G.news[i].text, "Crypto:", 7))) continue;
        idx[n++] = i;
    }
    gfx_textf(0, 2, C_HI, -1, U.nfilter ? "NEWS: %s" : "NEWS: all", G.a[U.cur].tk);
    gfx_textf(30, 2, C_DIM, -1, "%d items", n);
    if (U.nscroll > n - 1) U.nscroll = n > 0 ? n - 1 : 0;
    int row = 3;
    if (WIDE) {   /* one line each: when, what it is about, the story */
        hl_span(3, 0, COLS, C_PANEL);
        gfx_text(0, 3, " DATE             TICK   NAME                 STORY", C_DIM, -1);
        for (int k = U.nscroll, r = 4; k < n && r < R_END; k++, r++) {
            const News *e = &G.news[idx[k]];
            char d[24]; fmt_date(d, e->day, -1);
            int col = e->tone > 0 ? C_UP : e->tone < 0 ? C_DN : C_FG;
            gfx_textf(1, r, C_DIM, -1, "%s %02d:00", d, 10 + e->hour);
            if (e->asset < G.nassets) {
                gfx_text(18, r, G.a[e->asset].tk, G.a[e->asset].crypto ? C_CYAN : C_HI, -1);
                gfx_textf(25, r, C_DARK, -1, "%.20s", G.a[e->asset].name);
            }
            gfx_text(46, r, e->text, col, -1);
        }
        if (!n) gfx_text(1, 5, "No news yet.", C_DIM, -1);
        return;
    }
    for (int k = U.nscroll; k < n && row < R_END; k++) {
        const News *e = &G.news[idx[k]];
        char d[24]; fmt_date(d, e->day, -1);
        int col = e->tone > 0 ? C_UP : e->tone < 0 ? C_DN : C_FG;
        gfx_textf(0, row, C_DIM, -1, "%s %02d:00", d, 10 + e->hour);
        if (e->asset < G.nassets) gfx_text(18, row, G.a[e->asset].tk, G.a[e->asset].crypto ? C_CYAN : C_HI, -1);
        row++;
        if (row >= R_END) break;
        int len = (int)strlen(e->text);
        gfx_text(1, row, e->text, col, -1);
        row++;
        if (len > COLS - 1 && row < R_END) { gfx_text(3, row, e->text + COLS - 1, col, -1); row++; }
    }
    if (!n) gfx_text(1, 4, "No news yet.", C_DIM, -1);
}

int key_news(int k) {
    if (k == K_UP) { if (U.nscroll > 0) U.nscroll--; return 1; }
    if (k == K_DOWN) { U.nscroll++; return 1; }
    if (k == K_PGUP) { U.nscroll -= 6; if (U.nscroll < 0) U.nscroll = 0; return 1; }
    if (k == K_PGDN) { U.nscroll += 6; return 1; }
    if (k == 'f' || k == 'F') { U.nfilter = !U.nfilter; U.nscroll = 0; return 1; }
    return 0;
}

/* ================= 5: transaction log ================= */
static const char *SIDE_S[] = { "BUY", "SELL", "SHORT", "COVER" };

static void tape_list(int c0, int scroll);
void scr_log(void) {
    char b1[16], b2[16], b3[20];
    if (!U.ltape) {
        gfx_text(0, 2, "YOUR TRANSACTIONS", C_HI, -1);
        gfx_rows(3, 1, C_PANEL);
        gfx_text(0, 3, " DATE     SIDE  TICK       QTY     PRICE    CASH AFT", C_DIM, C_PANEL);
        int n = G.mylog_n;
        if (U.lscroll > n - 1) U.lscroll = n > 0 ? n - 1 : 0;
        for (int r = 0; r < R_END - 4 && U.lscroll + r < n; r++) {
            const LogEntry *e = &G.mylog[(G.mylog_head - 1 - U.lscroll - r + MAX_MYLOG * 2) % MAX_MYLOG];
            int row = 4 + r;
            gfx_textf(0, row, C_DIM, -1, "D%-4d%02dh", e->day + 1, 10 + e->hour);
            if (e->kind == 8 && e->asset < NUM_DRV) {      /* futures & currencies */
                gfx_text(9, row, SIDE_S[e->side], e->side == SIDE_BUY || e->side == SIDE_COVER ? C_UP : C_DN, -1);
                gfx_text(15, row, DRV_TK[e->asset], C_ORANGE, -1);
                fmt_price(b2, e->price); fmt_money(b3, e->cash_after);
                gfx_textf(22, row, C_FG, -1, "%7g %9s", e->qty, b2);
                gfx_textf(40, row, C_DIM, -1, "%13s", b3);
                continue;
            }
            if (e->kind == 10) {                            /* tax */
                fmt_money(b2, e->price); fmt_money(b3, e->cash_after);
                gfx_text(9, row, "TAX", C_ORANGE, -1);
                if (e->asset < G.nassets) gfx_text(15, row, G.a[e->asset].tk, asset_color(&G.a[e->asset]), -1);
                else gfx_text(15, row, "year", C_DIM, -1);
                gfx_textf(20, row, C_ORANGE, -1, "%19s", b2);
                gfx_textf(40, row, C_DIM, -1, "%13s", b3);
                continue;
            }
            const Asset *a = &G.a[e->asset];
            if (e->kind == 9) {                             /* insider trading fine */
                fmt_money(b2, e->price); fmt_money(b3, e->cash_after);
                gfx_text(9, row, "FINE", C_DN, -1);
                gfx_text(15, row, a->tk, asset_color(a), -1);
                gfx_textf(20, row, C_DN, -1, "%19s", b2);
                gfx_textf(40, row, C_DIM, -1, "%13s", b3);
                continue;
            }
            if (e->kind == 1) gfx_text(9, row, "DIV", C_HI, -1);
            else if (e->kind == 4) gfx_text(9, row, e->price > 0 ? "BUYOUT" : "BUST", e->price > 0 ? C_UP : C_DN, -1);
            else if (e->kind >= 5) gfx_text(9, row, e->kind == 5 ? (e->side == SIDE_BUY ? "+CALL" : "+PUT") :
                                                e->kind == 6 ? (e->side == SIDE_BUY ? "-CALL" : "-PUT") : "EXPIRY",
                                    e->kind == 5 ? C_UP : C_DN, -1);
            else gfx_text(9, row, SIDE_S[e->side], e->side == SIDE_BUY || e->side == SIDE_COVER ? C_UP : C_DN, -1);
            gfx_text(15, row, a->tk, asset_color(a), -1);
            fmt_qty(b1, a, e->qty); fmt_price(b2, e->price);
            fmt_money(b3, e->cash_after);
            gfx_textf(19, row, C_FG, -1, "%10s %9s", b1, b2);
            gfx_textf(40, row, C_DIM, -1, "%13s", b3);
        }
        if (!n) gfx_text(1, 5, "No trades yet.", C_DIM, -1);
        if (COLS >= 112) tape_list(56, 0);
    } else tape_list(0, U.lscroll);
}
/* the market tape at column c0 */
static void tape_list(int c0, int scroll) {
    char b1[24], b2[24], b3[24];
    int big = COLS - c0 >= 80;                 /* room for full names and the trade's value */
    int nw = big ? 26 : 18, cs = 6 + nw + 1, ct = cs + 7, cq = ct + 7;
    gfx_text(c0, 2, "MARKET TAPE (recent trades)", C_HI, -1);
    hl_span(3, c0, COLS - c0, C_PANEL);
    gfx_text(c0 + 1, 3, "TIME", C_DIM, -1); gfx_text(c0 + 6, 3, "WHO", C_DIM, -1);
    gfx_text(c0 + cs, 3, "SIDE", C_DIM, -1); gfx_text(c0 + ct, 3, "TICK", C_DIM, -1);
    gfx_text(c0 + cq + 6, 3, "QTY", C_DIM, -1); gfx_text(c0 + cq + 11, 3, "PRICE", C_DIM, -1);
    if (big) gfx_text(c0 + cq + 27, 3, "VALUE", C_DIM, -1);
    int n = G.tape_n;
    if (scroll > n - 1) scroll = n > 0 ? n - 1 : 0;
    for (int r = 0; r < R_END - 4 && scroll + r < n; r++) {
        const Tape *t = &G.tape[(G.tape_head - 1 - scroll - r + MAX_TAPE * 2) % MAX_TAPE];
        const Asset *a = &G.a[t->asset];
        int row = 4 + r;
        const char *who = t->owner == OWNER_PLAYER ? "You" : t->owner == OWNER_RETAIL ? "retail" : t->owner == OWNER_MM ? "market maker" : G.acc[t->owner].name;
        gfx_textf(c0 + 1, row, C_DIM, -1, "%02dh", 10 + t->hour);
        gfx_textf(c0 + 6, row, t->owner == 0 ? C_HI : C_FG, -1, "%.*s", nw, who);
        gfx_text(c0 + cs, row, SIDE_S[t->side], t->side == SIDE_BUY || t->side == SIDE_COVER ? C_UP : C_DN, -1);
        gfx_textf(c0 + ct, row, asset_color(a), -1, "%.6s", a->tk);
        fmt_qty(b1, a, t->qty); fmt_price(b2, t->price);
        gfx_textf(c0 + cq, row, C_FG, -1, "%9.9s %-10.10s", b1, b2);
        if (big) { fmt_money(b3, (double)t->qty * t->price); gfx_textf(c0 + cq + 21, row, C_DIM, -1, "%11.11s", b3); }
    }
}

int key_log(int k) {
    if (k == K_UP) { if (U.lscroll > 0) U.lscroll--; return 1; }
    if (k == K_DOWN) { U.lscroll++; return 1; }
    if (k == K_PGUP) { U.lscroll -= 10; if (U.lscroll < 0) U.lscroll = 0; return 1; }
    if (k == K_PGDN) { U.lscroll += 10; return 1; }
    if (k == 't' || k == 'T') { U.ltape = !U.ltape; U.lscroll = 0; return 1; }
    return 0;
}

/* ================= 6: orders ================= */
static int my_orders(Order **out) {
    int n = 0;
    for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].owner == 0) out[n++] = &G.ord[i];
    /* sort by id */
    for (int i = 1; i < n; i++) { Order *v = out[i]; int j = i - 1; while (j >= 0 && out[j]->id > v->id) { out[j + 1] = out[j]; j--; } out[j + 1] = v; }
    return n;
}

static const char *OT_S[] = { "MKT", "LMT", "STOP", "TRAIL", "TWAP" };

void scr_orders(void) {
    static Order *list[MAX_ORDERS];
    int n = my_orders(list);
    gfx_textf(0, 2, C_HI, -1, "WORKING ORDERS (%d)", n);
    gfx_rows(3, 1, C_PANEL);
    gfx_text(0, 3, " ID    SIDE  TICK  TYPE        QTY      PRICE  TIF", C_DIM, C_PANEL);
    if (U.osel >= n) U.osel = n - 1;
    if (U.osel < 0) U.osel = 0;
    int r = 0;
    for (; r < n && r < R_END - 11; r++) {
        Order *o = list[r]; const Asset *a = &G.a[o->asset];
        int row = 4 + r, sel = r == U.osel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        char q[16], p[16];
        fmt_qty(q, a, o->qty);
        if (o->type == OT_LIMIT) fmt_price(p, o->price);
        else if (o->type == OT_STOP || o->type == OT_TRAIL) { fmt_price(p, o->stop); }
        else sprintf(p, "%d left", o->twap_left);
        gfx_textf(0, row, C_DIM, bg, "%-5lu", (unsigned long)(o->id % 100000));
        gfx_text(6, row, SIDE_S[o->side], o->side == SIDE_BUY || o->side == SIDE_COVER ? C_UP : C_DN, bg);
        gfx_text(12, row, a->tk, C_FG, bg);
        gfx_text(18, row, OT_S[o->type], C_FG, bg);
        if (o->type == OT_TRAIL) gfx_textf(23, row, C_DIM, bg, "%.0f%%", o->trail * 100);
        gfx_textf(25, row, C_FG, bg, "%9s %10s", q, p);
        gfx_text(47, row, o->gtc ? "GTC" : "DAY", C_DIM, bg);
        if (o->oco) gfx_text(51, row, "OC", C_MAG, bg);
        if (WIDE) {   /* how far the price has to go, and the name */
            float trg = o->type == OT_LIMIT ? o->price : o->type == OT_STOP || o->type == OT_TRAIL ? o->stop : 0;
            fmt_price(p, a->price); gfx_textf(55, row, C_FG, -1, "%10s", p);
            if (trg > 0 && a->price > 0) gfx_textf(67, row, C_DIM, -1, "%+7.2f%%", (trg / a->price - 1) * 100);
            gfx_textf(78, row, C_DIM, -1, "%.*s", COLS - 79, a->name);
        }
    }
    if (WIDE) gfx_text(55, 3, "      LAST    AWAY   NAME", C_DIM, -1);
    if (!n) gfx_text(1, 5, "No working orders. Limit, stop, trailing and TWAP", C_DIM, -1), gfx_text(1, 6, "orders wait here until they fill or expire.", C_DIM, -1);
    /* alerts */
    int row = R_END - 6;
    gfx_rows(row, 1, C_PANEL);
    gfx_text(0, row, " PRICE ALERTS  (cmd: alert TICK >|< price)", C_DIM, C_PANEL);
    row++;
    for (int k = 0; k < MAX_ALERTS && row < R_END; k++) {
        const Alert *al = &G.alerts[k];
        if (!al->active) continue;
        char p[16]; fmt_price(p, al->price);
        gfx_textf(1, row++, C_FG, -1, "%d: %s %s %s", k + 1, G.a[al->asset].tk, al->above ? ">=" : "<=", p);
    }
}

int key_orders(int k) {
    static Order *list[MAX_ORDERS];
    int n = my_orders(list);
    if (nav(k, &U.osel, n)) return 1;
    if (!n) return 0;
    Order *o = list[U.osel < n ? U.osel : 0];
    if (k == 'x' || k == 'X' || k == K_DEL || k == K_BS) { ui_msg(C_DIM, "Cancelled #%lu", (unsigned long)o->id); cancel_order(o->id); return 1; }
    if (k == 'e' || k == 'E' || k == K_ENTER) { ticket_amend(o); return 1; }
    if (k == 'z' || k == 'Z') { int c = cancel_matching(0, -1); ui_msg(C_DIM, "Cancelled %d orders", c); return 1; }
    return 0;
}

/* ================= 7: brokers ================= */
static int ranked(int *out) {
    int n = 0;
    for (int w = 0; w <= G.nbrokers; w++) if (G.acc[w].active) out[n++] = w;
    for (int i = 1; i < n; i++) {
        int v = out[i]; double rv = equity_of(v) / G.acc[v].start;
        int j = i - 1;
        while (j >= 0 && equity_of(out[j]) / G.acc[out[j]].start < rv) { out[j + 1] = out[j]; j--; }
        out[j + 1] = v;
    }
    return n;
}

void scr_brokers(void) {
    static int list[MAX_ACCTS];
    int n = ranked(list);
    gfx_textf(0, 2, C_HI, -1, "LEAGUE TABLE (%d traders)", n);
    gfx_rows(3, 1, C_PANEL);
    gfx_text(0, 3, " #  NAME                 STRATEGY    EQUITY   RETURN", C_DIM, C_PANEL);
    static int scroll;
    int rows = WIDE ? R_END - 5 : R_END - 12, lw = WIDE ? 74 : COLS;
    if (WIDE) { hl_span(3, 0, lw, C_PANEL); gfx_text(0, 3, " #  NAME                 STRATEGY    EQUITY   RETURN    TODAY  TRADES", C_DIM, -1); }
    scroll_fix(&U.bsel, &scroll, n, rows);
    for (int r = 0; r < rows && scroll + r < n; r++) {
        int w = list[scroll + r]; const Account *b = &G.acc[w];
        int row = 4 + r, sel = scroll + r == U.bsel, bg = sel ? C_SEL : -1;
        if (sel) { hl_span(row, 0, lw, C_SEL); bg = -1; }
        double eq = equity_of(w); float ret = (float)(eq / b->start - 1);
        char e[20], p[12];
        if (eq >= 1e6) sprintf(e, "%.1fM", eq / 1e6); else sprintf(e, "%.0fK", eq / 1e3);
        fmt_pct(p, ret);
        gfx_textf(0, row, C_DIM, bg, "%2d", scroll + r + 1);
        char nm[21]; snprintf(nm, sizeof nm, "%.20s", b->name);
        gfx_text(4, row, nm, w == 0 ? C_HI : C_FG, bg);
        gfx_text(25, row, w == 0 ? "-" : strat_name(b->strat), C_DIM, bg);
        if (w && b->uni != UNI_STOCKS) gfx_text(34, row, b->uni == UNI_CRYPTO ? "c" : "*", C_CYAN, bg);
        gfx_textf(36, row, C_FG, bg, "%7s", e);
        gfx_textf(45, row, pct_color(ret), bg, "%8s", p);
        if (WIDE) {
            float td = b->eq_prev > 0 ? (float)(eq / b->eq_prev - 1) : 0;
            fmt_pct(p, td); gfx_textf(54, row, pct_color(td), -1, "%8s", p);
            gfx_textf(63, row, C_DIM, -1, "%7lu", (unsigned long)b->trades);
        }
    }
    if (WIDE && n) {   /* the selected trader's holdings, all of them that fit */
        int w = list[U.bsel]; const Account *b = &G.acc[w];
        int c0 = lw + 1, pw = COLS - c0;
        gfx_fill(lw * CW + 2, ROWY(2), 1, ROWY(R_END) - ROWY(2) - 2, C_DARK);
        pane_title(2, c0, pw, "", C_HI);
        gfx_textf(c0 + 1, 2, w == 0 ? C_HI : C_FG, -1, "%.30s", b->name);
        gfx_textf(c0 + 33, 2, C_DIM, -1, "%s", w == 0 ? "you" : strat_name(b->strat));
        char c[20]; fmt_money(c, b->cash);
        double eq = equity_of(w);
        int n0 = gfx_textf(c0 + 1, 3, C_DIM, -1, "cash %s   equity ", c);
        fmt_money(c, eq); gfx_textf(c0 + 1 + n0, 3, C_FG, -1, "%s", c);
        hl_span(5, c0, pw, C_PANEL);
        gfx_text(c0 + 1, 5, "HOLDING          QTY          VALUE  WEIGHT    DAY%", C_DIM, -1);
        static uint8_t used[MAX_ASSETS]; memset(used, 0, sizeof used);
        int r = 6, shown = 0;
        for (; r < R_END - 1; r++) {
            int best = -1; double bv = 0;
            for (int i = 0; i < G.nassets; i++) {
                double v = fabs((double)pos_of(w, i) * G.a[i].price);
                if (!used[i] && v > bv) { bv = v; best = i; }
            }
            if (best < 0) break;
            used[best] = 1; shown++;
            const Asset *a = &G.a[best];
            char v[20], q[16], d[12]; fmt_money(v, (double)pos_of(w, best) * a->price);
            fmt_qty(q, a, pos_of(w, best));
            float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0; fmt_pct(d, dc);
            gfx_text(c0 + 1, r, a->tk, asset_color(a), -1);
            gfx_textf(c0 + 7, r, pos_of(w, best) < 0 ? C_DN : C_FG, -1, "%12s %14s", q, v);
            gfx_textf(c0 + 36, r, C_DIM, -1, "%5.1f%%", eq > 0 ? bv / eq * 100 : 0.0);
            gfx_textf(c0 + 43, r, pct_color(dc), -1, "%8s", d);
        }
        if (!shown) gfx_text(c0 + 1, 6, "All cash", C_DIM, -1);
        return;
    }
    /* holdings of the selected broker */
    if (n) {
        int w = list[U.bsel]; const Account *b = &G.acc[w];
        int hr = 4 + rows;
        gfx_rows(hr, 1, C_PANEL);
        gfx_textf(0, hr, C_DIM, C_PANEL, " TOP HOLDINGS: %.24s  trades %lu", b->name, (unsigned long)b->trades);
        static uint8_t used[MAX_ASSETS]; memset(used, 0, sizeof used);
        for (int r = 0; r < 7; r++) {
            int best = -1; double bv = 0;
            for (int i = 0; i < G.nassets; i++) {
                double v = fabs((double)pos_of(w, i) * G.a[i].price);
                if (!used[i] && v > bv) { bv = v; best = i; }
            }
            if (best < 0) { if (r == 0) gfx_text(1, hr + 1, "All cash", C_DIM, -1); break; }
            used[best] = 1;
            char v[20], q[16]; fmt_money(v, (double)pos_of(w, best) * G.a[best].price);
            fmt_qty(q, &G.a[best], pos_of(w, best));
            gfx_textf(1, hr + 1 + r, pos_of(w, best) < 0 ? C_DN : C_FG, -1, "%-5s %12s %14s", G.a[best].tk, q, v);
        }
        char c[20]; fmt_money(c, b->cash);
        gfx_textf(36, hr + 1, C_DIM, -1, "cash");
        gfx_textf(36, hr + 2, C_FG, -1, "%s", c);
    }
}

int key_brokers(int k) {
    static int list[MAX_ACCTS];
    int n = ranked(list);
    return nav(k, &U.bsel, n);
}

/* ================= 8: macro ================= */
static void bar(int col, int row, int width, float v, int c) {
    /* v in -1..1 drawn around the centre */
    int x0 = col * CW + 1, y = ROWY(row) + 3, w = width * CW;
    gfx_fill(x0, y, w, CH - 6, C_PANEL);
    int mid = x0 + w / 2;
    int len = (int)(v * w / 2);
    if (len >= 0) gfx_fill(mid, y, len, CH - 6, c); else gfx_fill(mid + len, y, -len, CH - 6, c);
    gfx_fill(mid, y - 1, 1, CH - 4, C_DIM);
}

/* yields over the kept history: 2Y and 10Y, inverted stretches shaded */
static void eco_yields(void) {
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " YIELD CURVE  ", C_DIM, C_PANEL);
    gfx_text(14, 7, "2Y", C_ORANGE, C_PANEL); gfx_text(17, 7, "10Y", C_CYAN, C_PANEL);
    gfx_text(21, 7, "inverted", C_DN, C_DNBG);
    gfx_textf(31, 7, C_DIM, C_PANEL, "%d days", G.hist_n);
    int n = G.hist_n, x = 4 * CW, y = ROWY(8), w = (WIDE ? 55 * CW : SCR_W) - x - 2, h = (WIDE || TALL ? R_END - (WIDE ? 8 : 13) : 11) * CH;
    gfx_fill(x, y, w, h, C_PANEL);
    if (n < 2) return;
    int lo = 1 << 30, hi = -(1 << 30);
    for (int k = 0; k < n; k++) {
        int idx = (G.hist_pos - n + k + HIST * 4) % HIST;
        int a = G.y2_hist[idx], b = G.y10_hist[idx];
        lo = a < lo ? a : lo; lo = b < lo ? b : lo;
        hi = a > hi ? a : hi; hi = b > hi ? b : hi;
    }
    lo = (lo / 50) * 50; hi = (hi / 50 + 1) * 50;   /* half-percent grid */
    for (int g = lo; g <= hi; g += 50) {
        int gy = y + h - 2 - (int)((long)(g - lo) * (h - 3) / (hi - lo));
        gfx_fill(x, gy, w, 1, C_DARK);
        if (g % 100 == 0) gfx_textf(0, (gy - TOP) / CH, C_DIM, -1, "%d%%", g / 100);
    }
#define YY(v) (y + h - 2 - (int)((long)((v) - lo) * (h - 3) / (hi - lo)))
    int p2 = 0, p10 = 0, px = -1;
    for (int k = 0; k < n; k++) {
        int idx = (G.hist_pos - n + k + HIST * 4) % HIST;
        int cx = x + 1 + (int)((long)k * (w - 3) / (n - 1));
        int a = YY(G.y2_hist[idx]), b = YY(G.y10_hist[idx]);
        if (G.y10_hist[idx] < G.y2_hist[idx]) gfx_fill(cx, y + 1, (w - 3) / (n - 1) + 1, h - 2, C_DNBG);
        if (px >= 0) { gfx_line(px, p2, cx, a, C_ORANGE); gfx_line(px, p10, cx, b, C_CYAN); }
        px = cx; p2 = a; p10 = b;
    }
#undef YY
}

/* everything scheduled: rate decisions, jobs reports, earnings, dividends, coin unlocks, halvings, burns, expiries.
 * Events are kept as 4 bytes in the shared UI scratch area and worded when drawn. */
enum { CE_RATE, CE_JOBS, CE_EARN, CE_DIV, CE_UNLOCK, CE_SUPPLY, CE_COUPON, CE_EXPIRY };
typedef struct { int16_t d; uint8_t kind; uint16_t ai; } CalEv;
static void cal_text(const CalEv *e, char *t, int len, int *col) {
    const Asset *a = &G.a[e->ai];
    int mine = e->kind >= CE_EARN && e->kind <= CE_COUPON && G.ppos[e->ai] != 0;
    switch (e->kind) {
        case CE_RATE:   *col = C_HI; snprintf(t, len, "Rate decision (now %.2f%%)", G.m.rate * 100); break;
        case CE_JOBS:   *col = C_FG; snprintf(t, len, "Jobs report"); break;
        case CE_EARN:   *col = mine ? C_HI : C_DIM; snprintf(t, len, "%s earnings%s", a->tk, mine ? " (held)" : ""); break;
        case CE_DIV:    *col = mine ? C_UP : C_DIM; snprintf(t, len, "%s dividend pays", a->tk); break;
        case CE_UNLOCK: *col = C_ORANGE; snprintf(t, len, "%s unlocks %d%% of supply", a->tk, a->unlock_pct); break;
        case CE_SUPPLY: *col = C_CYAN; snprintf(t, len, "%s %s", a->tk, a->sector == SEC_C_L1 ? "halving" : "token burn"); break;
        case CE_COUPON: *col = mine ? C_UP : C_DIM; snprintf(t, len, "%s pays interest", a->tk); break;
        default:        *col = C_MAG; snprintf(t, len, "Options expire"); break;
    }
}
static void eco_calendar(void) {
    CalEv *ev = (CalEv *)ui_scratch;
    const int cap = UI_SCRATCH / (int)sizeof(CalEv);
    int n = 0;
    const int span = 63;
#define ADD(DD, K, AI) do { if (n < cap && (DD) >= G.day && (DD) <= G.day + span) { ev[n].d = (int16_t)(DD); ev[n].kind = (K); ev[n].ai = (uint16_t)(AI); n++; } } while (0)
    for (int d = G.day; d <= G.day + span; d++) {
        if (d % 42 == 20) ADD(d, CE_RATE, 0);
        if (d % 21 == 7) ADD(d, CE_JOBS, 0);
    }
    for (int i = 0; i < G.nstocks; i++) {
        const Asset *a = &G.a[i];
        if (a->delisted) continue;
        if (CFG.f_earnings) ADD(G.day + (EARN_PERIOD - (G.day + a->earn_off) % EARN_PERIOD) % EARN_PERIOD, CE_EARN, i);
        if (a->div_day >= 0) ADD(a->div_day, CE_DIV, i);
    }
    if (CFG.f_crypto) for (int i = G.nstocks; i < G.nstocks + n_coins(); i++) {
        const Asset *a = &G.a[i];
        if (a->delisted || a->stable) continue;
        if (a->unlock_day >= 0) ADD(a->unlock_day, CE_UNLOCK, i);
        if (a->supply_day >= 0) ADD(a->supply_day, CE_SUPPLY, i);
    }
    if (CFG.f_bonds) for (int i = bond0(); i < etf0(); i++)
        ADD(G.day + (21 - (G.day + G.a[i].earn_off) % 21) % 21, CE_COUPON, i);
    if (CFG.f_options) for (int k = 0; k < 3; k++) ADD(opt_expiry(k), CE_EXPIRY, 0);
#undef ADD
    for (int i = 1; i < n; i++) { CalEv t = ev[i]; int j = i - 1; while (j >= 0 && ev[j].d > t.d) { ev[j + 1] = ev[j]; j--; } ev[j + 1] = t; }
    gfx_rows(7, 1, C_PANEL);
    gfx_textf(0, 7, C_DIM, C_PANEL, " CALENDAR  next %d trading days  (%d events)", span, n);
    const int rows = WIDE ? R_END - 8 : R_END - 13;
    if (U.cal_scroll > n - rows) U.cal_scroll = n - rows > 0 ? n - rows : 0;
    for (int r = 0; r < rows && U.cal_scroll + r < n; r++) {
        const CalEv *e = &ev[U.cal_scroll + r];
        int nd = e->d - G.day;
        char dt[20]; fmt_date(dt, e->d, -1);
        if (nd == 0) gfx_text(1, 8 + r, "today", C_ORANGE, -1); else gfx_textf(1, 8 + r, nd == 1 ? C_ORANGE : C_DIM, -1, "%3dd", nd);
        gfx_textf(7, 8 + r, C_DIM, -1, "%-10.10s", dt);
        char t[34]; int col; cal_text(e, t, sizeof t, &col);
        gfx_text(18, 8 + r, t, col, -1);
    }
    if (!n) gfx_text(1, 9, "Nothing scheduled.", C_DIM, -1);
}

void scr_macro(void) {
    const Macro *m = &G.m;
    gfx_text(0, 2, "ECONOMY", C_HI, -1);
    gfx_textf(9, 2, C_FG, -1, "%s", phase_name(m->phase));
    gfx_textf(22, 2, C_DIM, -1, "(~%d days left)", m->phase_left);
    /* cycle diagram */
    int x = 0;
    for (int p = 0; p < NUM_PHASES; p++) {
        int on = p == m->phase;
        static const char *ab[] = { "EXP", "PEAK", "CONTR", "TROUGH", "RECOV" };
        x += gfx_text(x, 3, ab[p], on ? C_BG : C_DIM, on ? C_HI : -1) + 1;
        if (p < NUM_PHASES - 1) x += gfx_text(x, 3, ">", C_DARK, -1) + 1;
    }
    gfx_textf(0, 4, C_FG, -1, "GDP %+.1f%%  Infl %.1f%%  Rate %.2f%%  Unemp %.1f%%",
              m->gdp * 100, m->infl * 100, m->rate * 100, m->unemp * 100);
    gfx_text(0, 5, "Mood", C_DIM, -1); bar(6, 5, 18, m->sentiment, m->sentiment >= 0 ? C_UP : C_DN);
    if (CFG.f_crypto) {
        gfx_text(26, 5, "Crypto", C_DIM, -1); bar(33, 5, 18, m->c_sent, m->c_sent >= 0 ? C_CYAN : C_MAG);
        gfx_textf(26, 6, C_DIM, -1, "%s cycle, %d days", m->c_bull ? "bull" : "bear", m->c_left);
    }
    gfx_textf(0, 6, m->inverted ? C_DN : C_DIM, -1, "2Y %.2f 10Y %.2f%s", m->y2 * 100, m->y10 * 100, m->inverted ? " INV" : "");

    if (U.eco_view == 1) eco_yields();
    else if (U.eco_view == 2) eco_calendar();
    else {
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " SECTOR       20D%   DAY%   CYCLICAL", C_DIM, C_PANEL);
    int row = 8;
    for (int s = 0; s <= NUM_STOCK_SECTORS && row < 19; s++) {
        if (s == NUM_STOCK_SECTORS && !CFG.f_crypto) break;
        float r20 = 0, rd = 0, cy = 0; int n = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->stable || is_fund(a)) continue;
            if (s < NUM_STOCK_SECTORS ? a->sector != s : !a->crypto) continue;
            r20 += ret_days(a, 20); rd += a->price / a->prev_close - 1; cy += a->cyc; n++;
        }
        if (!n) continue;
        r20 /= n; rd /= n; cy /= n;
        char p1[12], p2[12]; fmt_pct(p1, r20); fmt_pct(p2, rd);
        gfx_text(1, row, s < NUM_STOCK_SECTORS ? sector_name(s) : "Crypto", s >= NUM_STOCK_SECTORS ? C_CYAN : C_FG, -1);
        gfx_textf(12, row, pct_color(r20), -1, "%7s", p1);
        gfx_textf(19, row, pct_color(rd), -1, "%7s", p2);
        if (s < NUM_STOCK_SECTORS) bar(28, row, 12, cy, cy >= 0 ? C_ORANGE : C_CYAN);
        else gfx_textf(28, row, C_DIM, -1, "%s cycle", G.m.c_bull ? "bull" : "bear");
        row++;
    }
    /* earnings calendar: the next stocks to report */
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " SECTOR       20D%   DAY%   CYCLICAL", C_DIM, C_PANEL);
    gfx_text(41, 7, "EARNINGS", C_DIM, C_PANEL);
    if (!CFG.f_earnings) gfx_text(41, 8, "off", C_DIM, -1);
    else {
        int used[MAX_STOCKS] = { 0 };
        for (int r = 8; r < (WIDE ? R_END : 19); r++) {
            int best = -1, bd = 1 << 30;
            for (int i = 0; i < G.nstocks; i++) {
                const Asset *a = &G.a[i];
                if (used[i] || a->delisted) continue;
                int nd = (EARN_PERIOD - (G.day + a->earn_off) % EARN_PERIOD) % EARN_PERIOD;
                if (nd < bd) { bd = nd; best = i; }
            }
            if (best < 0) break;
            used[best] = 1;
            int mine = G.ppos[best] != 0;
            gfx_textf(41, r, mine ? C_HI : C_FG, -1, "%-5s", G.a[best].tk);
            if (bd == 0) gfx_text(47, r, "today", C_ORANGE, -1);
            else gfx_textf(47, r, bd == 1 ? C_ORANGE : C_DIM, -1, "%3dd", bd);
        }
    }
    }
    if (WIDE) {   /* the indices on the right, a year of each */
        int c0 = 56, w = COLS - c0, two = CFG.f_crypto, h = (R_END - 8) / (two ? 2 : 1) - 2;
        double si = G.idx_base > 0 ? 1000.0 * index_value(0) / G.idx_base : 0;
        pane_title(7, c0, w, "", C_DIM);
        gfx_textf(c0 + 1, 7, C_DIM, -1, "STOCK INDEX  PX %.1f   the last year", si);
        draw_series(c0 * CW, ROWY(8), w * CW - 2, h * CH, G.idx_hist, NULL, 365, C_HI);
        if (two) {
            int r = 8 + h + 1;
            double cx = G.cidx_base > 0 ? 1000.0 * index_value(1) / G.cidx_base : 0;
            pane_title(r, c0, w, "", C_DIM);
            gfx_textf(c0 + 1, r, C_DIM, -1, "CRYPTO INDEX  %.1f   the last year", cx);
            draw_series(c0 * CW, ROWY(r + 1), w * CW - 2, h * CH, G.cidx_hist, NULL, 365, C_CYAN);
        }
        return;
    }
    if (!CFG.f_crypto) {
        gfx_text(0, 19, "Stock index", C_DIM, -1);
        draw_series(0, ROWY(20), COLS * CW, (R_END - 20) * CH - 2, G.idx_hist, NULL, 199, C_HI);
        return;
    }
    gfx_text(0, 19, "Stock index", C_DIM, -1);
    gfx_text(27, 19, "Crypto index", C_DIM, -1);
    draw_series(0, ROWY(20), 26 * CW, (R_END - 20) * CH - 2, G.idx_hist, NULL, 199, C_HI);
    draw_series(27 * CW, ROWY(20), (COLS - 27) * CW, (R_END - 20) * CH - 2, G.cidx_hist, NULL, 199, C_CYAN);
}
int key_macro(int k) {
    if (k == 'v' || k == 'V') { U.eco_view = (U.eco_view + 1) % 3; U.cal_scroll = 0; return 1; }
    if (U.eco_view == 2 && k == K_DOWN) { U.cal_scroll++; return 1; }
    if (U.eco_view == 2 && k == K_UP) { if (U.cal_scroll > 0) U.cal_scroll--; return 1; }
    return 0;
}

/* ================= 9: saves ================= */
static void slot_line(int row, int slot, int sel, int card) {
    int32_t d = 0; double e = 0; uint32_t s = 0;
    int bg = sel ? C_SEL : -1;
    if (sel) hl_row(row, C_SEL);
    gfx_textf(1, row, C_HI, bg, slot == 0 ? "Auto" : "Slot %d", slot);
    if (card && slot_info(slot, &d, &e, &s)) {
        char eq[20], dt[20]; fmt_money(eq, e); fmt_date(dt, d, -1);
        gfx_textf(9, row, C_FG, bg, "Day %-5ld %-11s %s", (long)d + 1, dt, eq);
        gfx_textf(45, row, C_DIM, bg, "#%lu", (unsigned long)(s % 100000));
    } else gfx_text(9, row, "empty", C_DIM, bg);
}

void scr_saves(void) {
    gfx_text(0, 2, "SAVED GAMES", C_HI, -1);
    char info[64];
    int card = plat_fs_info(info, sizeof info);
    gfx_text(14, 2, card ? "Folder: PicoMarket/" : "CAN'T WRITE THE SAVE FOLDER", card ? C_DIM : C_DN, -1);
    for (int i = 0; i < NUM_SAVE_SLOTS; i++) slot_line(3 + i, i, U.ssel == i, card);
    int r = 4 + NUM_SAVE_SLOTS;
    if (U.confirm_slot >= 0)
        gfx_textf(0, r, C_ORANGE, -1, "Press %c again to %s %s", U.confirm_key,
                  U.confirm_key == 'D' ? "delete" : "overwrite", slot_file(U.confirm_slot));
    else if (!card) gfx_text(0, r, "The save folder can't be written. R: retry.", C_ORANGE, -1);
    else gfx_textf(0, r, C_DIM, -1, "File: %s", slot_file(U.ssel));
    gfx_text(0, r + 2, "Saves are plain-text files with the whole world:", C_DIM, -1);
    gfx_text(0, r + 3, "prices, books, every account, news and logs.", C_DIM, -1);
    char as[24];
    if (CFG.autosave) snprintf(as, sizeof as, "every %d days", AUTOSAVE_DAYS[CFG.autosave]); else strcpy(as, "off");
    gfx_textf(0, r + 4, C_DIM, -1, "Autosave %s. F5 quick-saves to slot %d.", as, CFG.quick_slot);
    gfx_textf(0, r + 6, C_DIM, -1, "World seed %lu   Day %ld", (unsigned long)G.seed, (long)G.day + 1);
    if (G.cheated) gfx_textf(0, r + 7, C_MAG, -1, "Admin commands used in this game (%d%s).", G.cheated, G.cheated == 255 ? "+" : "");
}

int key_saves(int k) {
    int ns = NUM_SAVE_SLOTS;
    if (k != 's' && k != 'S' && k != 'd' && k != 'D') U.confirm_slot = -1;
    if (nav(k, &U.ssel, ns)) return 1;
    if (k == 'r' || k == 'R') { plat_fs_rescan(); ui_msg(plat_fs_ready() ? C_UP : C_DN, plat_fs_ready() ? "Save folder ready" : "Save folder not writable"); return 1; }
    if (!plat_fs_ready() && (k == 's' || k == 'S' || k == 'd' || k == 'D' || k == K_ENTER || k == 'l' || k == 'L')) {
        ui_msg(C_DN, "Can't write the save folder (R retries)"); game_sfx(SFX_ERROR); return 1;
    }
    int32_t d; double e; uint32_t sd;
    if (k == 's' || k == 'S') {
        if (U.ssel == 0) { ui_msg(C_DIM, "Auto is the autosave; pick slot 1-%d", ns - 1); return 1; }
        if (CFG.confirm_overwrite && slot_info(U.ssel, &d, &e, &sd) && !(U.confirm_slot == U.ssel && U.confirm_key == 'S')) {
            U.confirm_slot = U.ssel; U.confirm_key = 'S'; return 1;
        }
        U.confirm_slot = -1;
        int ok = ui_save(U.ssel);
        ui_msg(ok ? C_UP : C_DN, ok ? "Saved to %s" : "Save to %s failed", slot_file(U.ssel));
        return 1;
    }
    if (k == 'd' || k == 'D') {
        if (!slot_info(U.ssel, &d, &e, &sd)) { ui_msg(C_DIM, "Nothing to delete"); return 1; }
        if (!(U.confirm_slot == U.ssel && U.confirm_key == 'D')) { U.confirm_slot = U.ssel; U.confirm_key = 'D'; return 1; }
        U.confirm_slot = -1;
        int ok = delete_save(U.ssel);
        ui_msg(ok ? C_UP : C_DN, ok ? "Deleted %s" : "Could not delete %s", slot_file(U.ssel));
        return 1;
    }
    if (k == K_ENTER || k == 'l' || k == 'L') {
        ui_msg(C_HI, "Loading %s...", slot_file(U.ssel));
        cpu_boost(); int r = load_game(U.ssel);
        if (r > 0) {
            U.running = 0; U.have_game = 1; U.screen = SCR_MARKET;
            if (r == 2) ui_msg(C_ORANGE, "Loaded %s (edited outside the game)", slot_file(U.ssel));
            else ui_msg(C_UP, "Loaded %s", slot_file(U.ssel));
        }
        else if (r < 0) ui_msg(C_DN, "%s is not a PicoMarket save", slot_file(U.ssel));
        else ui_msg(C_DN, "%s is empty", slot_file(U.ssel));
        return 1;
    }
    if (k == 'n' || k == 'N') { U.running = 0; U.screen = SCR_NEWGAME; return 1; }
    return 0;
}

/* ================= 0: help ================= */
static const char *HELP[][18] = {
  { "PICOMARKET - trade stocks and crypto against",
    "a living market of AI funds, retail flow and a",
    "market maker. Grow your equity.",
    "",
    "Time runs on its own: one tick = one hour,",
    "7 trading hours a day (10:00-16:00).",
    "  Space   pause / resume",
    "  + / -   x0.25 .. x100 (15 steps)",
    "  .  F2  F3  step 1 hour / 1 day / 1 week",
    "  1-7,0   hubs (again: next page)  F1 help",
    "  : or /  type a command     F5 quick save",
    "  M       main menu          (Up/Dn on : = last 16)",
    "speed x7 | speed 3s (3 real s per game hour)",
    "step 6h | step 2d | step 1w (paused jumps)",
    "Steps and the clock stop on stops & alerts.",
    "Pages: Left/Right" },
  { "TRADING",
    "On Market/Asset: B buy  S sell  H short",
    "C cover. In the order ticket:",
    "  Up/Down   pick a field",
    "  Left/Right change it (type, % size presets,",
    "            price nudges)",
    "  digits    type a number   Enter  send",
    "Order types: Market, Limit, Stop, Trailing",
    "stop, TWAP (split into hourly slices).",
    "Buy and short orders can carry a stop-loss",
    "and take-profit (a bracket, one cancels other).",
    "",
    "Big orders walk the book: watch the slippage",
    "estimate. Market orders stop 6% through the",
    "touch. Fees: 0.05% stocks (min $1), 0.15%",
    "crypto. Idle cash earns interest." },
  { "SHORTS & MARGIN",
    "Longs are paid in full. A short locks 150%",
    "of its value in cash and pays a borrow fee",
    "that rises when many traders short the same",
    "name. Shorts owe dividends.",
    "If equity falls below 30% of your short",
    "exposure you get a margin call: shorts are",
    "bought in at market.",
    "",
    "PRICES move with order flow, news, earnings,",
    "the economic cycle and the crypto cycle, and",
    "drift toward each asset's fundamental value.",
    "Earnings come every 63 days; payers declare a",
    "dividend paid ten days later.",
    "Defensive sectors hold up in contractions,",
    "cyclicals lead recoveries (4 World > Eco)." },
  { "COMMANDS  (press : then type)",
    "buy NOVA 100          sell NOVA all",
    "buy NOVA $5000        buy NOVA 100 @ 41.5 gtc",
    "short NOVA 50         cover NOVA all",
    "sell NOVA 100 stop 38      (stop order)",
    "sell NOVA all trail 8      (8% trailing)",
    "buy NOVA 5000 twap 7       (7 hourly slices)",
    "buy NOVA 100 sl 38 tp 50   (bracket)",
    "close NOVA | close all     cancel 1234|all",
    "amend 1234 price 41 qty 50",
    "alert NOVA > 50       go NOVA     watch NOVA",
    "save 2 | load 2 | speed x3 | new [seed]",
    "deposit 5k 2 | withdraw all | borrow 20k 5y",
    "/help                 admin: cheats & sandbox",
    "Amounts: 5000, $5,000, 5k, 2.5m. Not case-",
    "sensitive. help CMD shows how to use one." },
  { "OPTIONS",
    "On a stock's page press O for its option chain.",
    "A CALL pays if the price ends above the strike,",
    "a PUT if it ends below. 1 contract = 100 shares;",
    "the most you can lose is what you paid.",
    "  Up/Down strike   Left/Right call or put",
    "  [ ] expiry   Enter, digits, Enter: buy",
    "Expiries come every 21 trading days. At the",
    "close on expiry day options in the money pay",
    "out in cash; the rest expire worthless.",
    "Sell early from the portfolio (3): pick, X.",
    "",
    "G on a stock's page opens the big chart:",
    "Left/Right move the cursor, [ ] range,",
    "V candles/line, M moving averages 20 & 50." },
  { "COMPANIES COME AND GO",
    "Heavily indebted or loss-making companies can",
    "hit a debt crisis (orange ticker). Weeks later",
    "they are rescued (shares diluted) or go",
    "bankrupt: shares are cancelled, worth 0, and",
    "shorts keep their gains. Some companies are",
    "bought out at a premium in cash.",
    "A new company then IPOs in the empty slot,",
    "usually priced below fair value: it may pop.",
    "",
    "SAVES live in the PicoMarket folder next to",
    "the program as readable text files",
    "(autosave.txt, save1-8.txt), with settings in",
    "settings.config. Settings (themes, currency,",
    "sounds, autosave) are on the main menu." },
    { "SETTINGS & THE TRADE JOURNAL",
    "Main menu > Settings. Features can be turned",
    "off at any time, even mid-game: options,",
    "crypto, shorting, stop/trailing/TWAP orders,",
    "IPOs, bankruptcies, takeovers, surprise news,",
    "earnings, the broker tab and stock splits.",
    "Rules: fees (percent, none or flat 5) and",
    "volatility (calm, normal, chaotic).",
    "Look: 12 themes, accent colour, big numbers",
    "as 1.23M, decimals, date style and what the",
    "header bar shows.",
    "TRADE JOURNAL: switch it on to write CSV",
    "files (trades, events, daily net worth) for",
    "a spreadsheet. Pick what is recorded",
    "and how often it is written: every day, week,",
    "month or only when you save.",
    "Economy (4 World) lists the next earnings." },
    { "BONDS, INDEX FUNDS & ANALYSIS",
    "BONDS: BILL GOV2 GOV10 GOV30 HYLD INFL MUNI pay",
    "monthly. Rising yields push their prices down,",
    "GOV30 most. MUNI is tax-free. Screen 8, V: curve.",
    "INDEX FUNDS: MKT holds every stock; XTEC etc.",
    "hold one sector. They move with their stocks",
    "and pass on dividends monthly. Filter: T.",
    "Market list: O cycles sorts, each high-to-low",
    "then low-to-high. V: compact, prices, value",
    "(cap P/E yield 52-day range P&L), big text.",
    "PORTFOLIO (3), A: beta, mix, bond share, max",
    "drawdown, Sharpe ratio, and what a 1% rise in",
    "rates or a 10% fall in stocks would cost you.",
    "ECONOMY (4 World), V: the calendar of rate",
    "decisions, jobs reports, earnings, dividends,",
    "coin unlocks, halvings, burns and expiries.",
    "Settings: reinvest, chart colours, explain news,",
    "ETFs, CPU speed & boost, font, market view." },
    { "HEATMAP, FUTURES & FX, TIPS, REVIEW",
    "Q on Market: heatmap. Tiles sized by market cap,",
    "grouped by sector, coloured by day %. V: 20/60",
    "day, T: stocks/crypto/bonds, Enter opens it.",
    "F4: futures on PX, OIL, GOLD and four currency",
    "pairs. B/S buy/sell a lot, [ ] lot size, X close.",
    "Or type: buy OIL 2 | sell EURUSD 5000 | close PX",
    "Futures settle to cash each close, expire every",
    "21 days and roll on (Settings). Currencies pay",
    "or charge the rate gap daily (carry). Margin is",
    "held against your cash; too little = closed.",
    "RUMOUR: public, priced in part, often false.",
    "TIP: private, usually true. Trading on it is",
    "insider dealing: regulators may probe and fine",
    "you twice the profit plus costs.",
    "Portfolio, R: trade review - win rate, average",
    "hold, best, worst and recent round trips." },
    { "SCENARIOS & CHALLENGES",
    "Main menu > Scenarios & challenges.",
    "SCENARIOS: five fixed starts, each with a goal:",
    " Rate shock, Crypto winter, Bankrupt-or-bust,",
    " Small account, Beat the funds.",
    "CHALLENGES: a six-digit code picks the world,",
    "a goal, a time limit (3, 6 or 12 months) and",
    "maybe a rule: no shorting, no crypto, no",
    "options, no futures, or a floor your net worth",
    "must never fall below. Same code, same",
    "challenge: share it with friends.",
    "YOUR OWN: + Create your own, or C to copy one.",
    "Set world, conditions, goal, rules; SAVE writes",
    "Challenges/NAME.scn or .chal. E edit, D delete,",
    "S shows a share code; type one on the Code line.",
    "F6 or `goal`: goal, time left, progress. S there",
    "saves the game's goal as your own. Admin",
    "commands make a result unranked." },
    { "KEYS & SCREENS",
    "Eight hubs. Press a hub's number again to step",
    "through its pages (shown at the right of the",
    "tab bar):",
    " 1 Mkt    List, Heatmap",
    " 2 Asset  Quote, Chart",
    " 3 Me     Portfolio, Orders, Review",
    " 4 World  News, Economy, Brokers",
    " 5 Desk   Futures & FX, Log",
    " 6 Options (open stock)   7 Bank   0 Save",
    " :  a command     /  an admin command",
    " F1 help for this screen (F1 again: back)",
    " F2/F3 step a day/week  F4 futures",
    " F5 quick save  F6 goal  F7 heatmap  F8 chart",
    " F9 options  F10 admin menu",
    "Bottom bar: worth, cash, loan, margin, index.",
    "Tab completes commands. tour: replay the tour." },
    { "THE BANKS (7)",
    "Eight banks, each a listed finance company or",
    "a private bank that follows a fund. </> picks.",
    "Each sets its own deposit and loan rates.",
    "DEPOSITS: no term. In and out any time, free.",
    "  deposit 5k [BANK]    withdraw 5k|all [BANK]",
    "LOANS: a credit line at each bank (floating)",
    "or up to 4 fixed-rate term loans, 1-360 months",
    "  borrow 20k [5y [monthly|yearly]] [@BANK]",
    "  repay 5k|all [@BANK]    lines first",
    "All debt <= equity x 100% (AAA) .. 0 (CCC).",
    "A WEAK bank (its stock down 45% in 60 days or",
    "in a debt crisis) pays more and stops lending.",
    "If its stock goes BANKRUPT the bank fails:",
    "$250k insured, half the rest back; your debts",
    "move to the bank that takes its place.",
    "Equity < debt/3: LOAN MARGIN CALL, -2 grades." },
    { "ADMIN COMMANDS 1/3  (press / then type)",
    "Admin commands start with /. Each is logged in",
    "the game is marked as using them.",
    "MARKET & TIME",
    " /crash [PCT] / boom [PCT]",
    " /news TK|sector|market|crypto PCT",
    " /pump TK PCT / dump TK PCT",
    " /price TK P     /vol TK PCT",
    " /halt TK [HRS]  /unhalt TK",
    " /phase expansion|peak|contraction|",
    "             trough|recovery",
    " /rate PCT       /freeze",
    " /skip DAYS      /day N",
    "CORPORATE",
    " /ipo            /takeover TK [PCT]",
    " /split TK 3 | 1:10   /crisis TK",
    " /dividend TK AMT     /earnings TK",
    " /bankrupt TK    /rename TK NEW [Name]" },
    { "ADMIN COMMANDS 2/3",
    "YOU & THE BROKERS",
    " /cash N         (negative takes cash)",
    " /give TK QTY    (negative = short)",
    " /clear          close everything",
    " /undo           undo your last trade",
    " /resetstats     returns count from now",
    " /broker add [strategy]",
    " /broker NAME cash N",
    " /broker NAME remove",
    "   (NAME = first word of the fund's name)",
    "UTILITY",
    " /fair [TK]      fair value vs price",
    " /reveal         show fair values",
    " /nomargin       margin calls on/off",
    " /freetrade      fees on/off",
    " /log            how many were used",
    " /bank ...       see the last page" },
    { "ADMIN COMMANDS 3/3",
    "RATES & BONDS",
    " /yield 2y|10y|hy PCT   set a yield",
    "   (hy = high-yield spread over government)",
    " /invert [PCT]   10Y below 2Y by PCT",
    "                      (default 0.5)",
    "CRYPTO EVENTS",
    " /depeg [PCT]    stablecoin off its peg",
    "                      (-20 default, 0 = fix)",
    " /unlock COIN [PCT]   token unlock now",
    " /halving COIN        cut new supply",
    " /burn COIN [PCT]     burn supply",
    " /hype COIN -1..1     set its own hype",
    "",
    "Bonds and index funds can't split, report",
    "earnings or go bankrupt.",
    "" },
    { "ADMIN: THE BANKS   (BANK = 1 to 8)",
    " /bank N rate dep|loan PCT|market",
    "                      fix a bank's rate",
    " /bank N fail         it collapses now",
    " /bank N tie TK       tie it to a finance",
    "                      stock or an ETF",
    " /banks               eight new banks",
    " /loan AMT [BANK]     set a credit line",
    " /deposit AMT [BANK]  a free deposit",
    " /tloan AMT TERM [monthly|yearly] [BANK]",
    " /forgive [all|lines|N]  write debt off",
    " /credit GRADE        AAA AA A BBB BB B CCC",
    " /freeloans           loan interest on/off",
    " /loancall            a loan margin call now",
    " /bankreset           no deposits or debt",
    "/rate PCT moves the policy rate; the banks'",
    "rates follow it." },
};
#define NHELP (int)(sizeof HELP / sizeof HELP[0])

/* the topic list: a short name and what the page covers */
static const char *const TOPIC[][2] = {
    { "Basics",          "time, speed, the main keys" },
    { "Trading",         "the order ticket, order types" },
    { "Shorts & margin", "shorting, margin calls, prices" },
    { "Commands",        "everything you can type" },
    { "Options & chart", "calls, puts, the big chart" },
    { "Companies",       "crises, bankruptcy, IPOs, saves" },
    { "Settings",        "features, rules, the journal" },
    { "Bonds & funds",   "bonds, index funds, analytics" },
    { "Heatmap & FX",    "heatmap, futures, tips, review" },
    { "Scenarios",       "scenarios and challenges" },
    { "Keys & hubs",     "every key and hub page" },
    { "The banks",       "deposits, loans, bank failures" },
    { "Admin 1",         "market, time, companies" },
    { "Admin 2",         "you, the brokers, utility" },
    { "Admin 3",         "rates, bonds, crypto events" },
    { "Admin 4",         "the banks" },
};
#define NTOPIC (int)(sizeof TOPIC / sizeof TOPIC[0])
_Static_assert(NTOPIC == NHELP, "one topic per help page");

/* a heading: no lower-case letters before the first two spaces or the end */
static int help_heading(const char *t) {
    int up = 0;
    for (const char *p = t; *p && !(p[0] == ' ' && p[1] == ' '); p++) {
        if (*p >= 'a' && *p <= 'z') return 0;
        if (*p >= 'A' && *p <= 'Z') up++;
    }
    return up >= 3;
}
static void help_line(int row, const char *t) {
    if (help_heading(t)) { gfx_text(1, row, t, C_HI, -1); return; }
    int i = 0; while (t[i] == ' ') i++;
    if (t[i] == '/') {   /* an admin command: the command in magenta, the note after it dim */
        int e = i; while (t[e] && !(t[e] == ' ' && t[e + 1] == ' ')) e++;
        char a[64]; int n = e < 63 ? e : 63; memcpy(a, t, n); a[n] = 0;
        gfx_text(1, row, a, C_MAG, -1); gfx_text(1 + n, row, t + n, C_DIM, -1); return;
    }
    if (i >= 2 && i < 8 && t[i]) {   /* an indented key or example: the key part highlighted */
        int e = i; while (t[e] && !(t[e] == ' ' && t[e + 1] == ' ')) e++;
        if (!t[e]) { e = i; while (t[e] && t[e] != ' ') e++; }   /* no gap: just the first word */
        char a[64]; int n = e < 63 ? e : 63; memcpy(a, t, n); a[n] = 0;
        gfx_text(1, row, a, C_CYAN, -1); gfx_text(1 + n, row, t + n, C_FG, -1); return;
    }
    gfx_text(1, row, t, C_FG, -1);
}

void help_open(int page) {   /* page < 0: the topic list */
    U.screen = SCR_HELP;
    if (page >= 0 && page < NHELP) { U.hpage = page; U.hlist = 0; } else U.hlist = 1;
}

static void help_pick(int id) { U.hpage = id; U.hlist = 0; }
void scr_help(void) {
    if (U.hpage < 0 || U.hpage >= NHELP) U.hpage = 0;
    if (WIDE) {   /* a big screen: the topics on the left, the page beside them */
        const int LW = 52;
        gfx_rows(2, 1, C_PANEL);
        gfx_text(1, 2, "HELP", C_HI, C_PANEL);
        gfx_text(7, 2, "Up/Dn or click a topic", C_DIM, C_PANEL);
        for (int i = 0; i < NTOPIC; i++) {
            int row = 4 + i + (i >= 12), on = i == U.hpage, bg = on ? C_SEL : -1;
            if (i == 12) gfx_text(1, row - 1, "ADMIN (also F10)", C_MAG, -1);
            if (on) { gfx_fill(0, ROWY(row), (LW - 1) * CW, CH, C_SEL); gfx_fill(0, ROWY(row), 2, CH, C_HI); }
            gfx_textf(1, row, on ? C_HI : C_DIM, bg, "%2d", i + 1);
            gfx_text(4, row, TOPIC[i][0], on ? C_HI : i >= 12 ? C_MAG : C_FG, bg);
            gfx_textf(21, row, on ? C_FG : C_DIM, bg, "%.29s", TOPIC[i][1]);
            ui_hit(0, row, LW - 1, i, help_pick);
        }
        gfx_fill(LW * CW - 4, ROWY(2), 1, ROWY(R_END) - ROWY(2), C_DARK);
        gfx_view(LW * CW, 0, (SCR_W - LW * CW) & ~1, ROWY(R_END));
        gfx_rows(2, 1, C_PANEL);
        gfx_text(1, 2, HELP[U.hpage][0], C_HI, C_PANEL);
        gfx_textf(COLS - 6, 2, C_DIM, C_PANEL, "%2d/%d", U.hpage + 1, NHELP);
        for (int i = 1; i < 18 && HELP[U.hpage][i]; i++) help_line(3 + i, HELP[U.hpage][i]);
        gfx_view_end();
        return;
    }
    if (U.hlist) {
        gfx_rows(2, 1, C_PANEL);
        gfx_text(1, 2, "HELP", C_HI, C_PANEL);
        gfx_text(7, 2, "pick a topic, Enter to read it", C_DIM, C_PANEL);
        for (int i = 0; i < NTOPIC; i++) {
            int row = 4 + i + (i >= 12), on = i == U.hpage, bg = on ? C_SEL : -1;
            if (i == 12) gfx_text(1, row - 1, "ADMIN (also F10)", C_MAG, -1);
            if (on) gfx_rows(row, 1, C_SEL);
            gfx_textf(1, row, on ? C_HI : C_DIM, bg, "%2d", i + 1);
            gfx_text(4, row, TOPIC[i][0], on ? C_HI : i >= 12 ? C_MAG : C_FG, bg);
            gfx_text(21, row, TOPIC[i][1], on ? C_FG : C_DIM, bg);
        }
        return;
    }
    gfx_rows(2, 1, C_SEL);
    gfx_text(1, 2, HELP[U.hpage][0], C_HI, C_SEL);
    gfx_textf(COLS - 6, 2, C_DIM, C_SEL, "%2d/%d", U.hpage + 1, NHELP);
    for (int i = 1; i < 18 && HELP[U.hpage][i]; i++) help_line(3 + i, HELP[U.hpage][i]);
    /* where the arrows lead */
    gfx_textf(1, 23, C_DIM, -1, "%s%.18s", U.hpage > 0 ? "< " : "  ", U.hpage > 0 ? TOPIC[U.hpage - 1][0] : "");
    if (U.hpage < NHELP - 1) {
        char r[32]; snprintf(r, sizeof r, "%.18s >", TOPIC[U.hpage + 1][0]);
        gfx_text(COLS - 1 - (int)strlen(r), 23, r, C_DIM, -1);
    }
}

int key_help(int k) {
    if (U.hlist) {
        if (k == K_DOWN) { if (U.hpage < NHELP - 1) U.hpage++; return 1; }
        if (k == K_UP) { if (U.hpage > 0) U.hpage--; return 1; }
        if (k == K_PGDN) { U.hpage = NHELP - 1; return 1; }
        if (k == K_PGUP) { U.hpage = 0; return 1; }
        if (k == K_ENTER || k == K_RIGHT) { U.hlist = 0; return 1; }
        return 0;
    }
    if (k == K_RIGHT || k == K_DOWN || k == K_PGDN) { if (U.hpage < NHELP - 1) U.hpage++; return 1; }
    if (k == K_LEFT || k == K_UP || k == K_PGUP) { if (U.hpage > 0) U.hpage--; return 1; }
    if (k == K_ESC || k == K_BS || k == K_ENTER) { U.hlist = 1; return 1; }
    return 0;
}

/* ================= main menu ================= */
static const char *MENU[] = { "Continue (autosave)", "New game", "Scenarios & challenges", "Load game", "Settings", "Help" };
#define NMENU 6

static void menu_pick(int i) { U.menu_sel = i; key_menu(K_ENTER); }   /* one click or tap opens it */
void scr_menu(void) {
    /* the hero: title band fading into the background */
    int hero = ROWY(8);
    gfx_fill(0, 0, SCR_W, hero - 24, C_BAR);
    for (int y = hero - 24; y < hero; y++)            /* thinning dither: bar -> background */
        for (int x = 0; x < SCR_W; x++)
            if (((x * 7 + y * 3) % 24) < (hero - y)) gfx_pixel(x, y, C_BAR);
    /* a candlestick strip under the title, half-toned so it stays in the background */
    uint32_t s = 20240601; float p = 0;
    for (int x = 3; x < SCR_W - 3; x += 7) {
        s = hash32(s + (uint32_t)x);
        float o = p; p += ((int)(s % 23) - 10) * 0.8f;
        if (p > 16) p = 16;
        if (p < -16) p = -16;
        int up = p >= o, c = up ? C_UP : C_DN;
        int y0 = 100 - (int)(up ? p : o), y1 = 100 - (int)(up ? o : p);
        if (y1 - y0 < 2) y1 = y0 + 2;
        int wk = (int)((s >> 8) % 5) + 2;
        gfx_dither(x + 2, y0 - wk, 1, y1 - y0 + 2 * wk, c, C_BG);
        gfx_dither(x, y0, 5, y1 - y0, c, up ? C_UPBG : C_DNBG);
    }
    const char *t = "PicoMarket";
    int x0 = (SCR_W - (int)strlen(t) * 18) / 2;
    for (int i = 0; t[i]; i++) gfx_char_scaled(x0 + i * 18 + 2, 20, t[i], 3, C_BG);   /* shadow */
    for (int i = 0; t[i]; i++) gfx_char_scaled(x0 + i * 18, 18, t[i], 3, C_HI);
    gfx_fill(x0, 18 + 3 * CH - 2, (int)strlen(t) * 18 - 3, 2, C_HI);
    const char *sub = "stock & crypto market simulator";
    gfx_text_px((SCR_W - (int)strlen(sub) * CW) / 2, 18 + 3 * CH + 4, sub, C_LIGHT, -1);

    /* the menu: a card with a lit selection */
    int32_t d = 0; double e = 0; uint32_t sd = 0;
    int has_auto = slot_info(0, &d, &e, &sd);
    int cx = 44, cw = SCR_W - 88, cy = ROWY(10) + 2, ch = ROWY(22) - cy + 4;
    gfx_shadow(cx + 3, cy + 3, cw, ch);
    gfx_round(cx - 1, cy - 1, cw + 2, ch + 2, C_DARK);
    gfx_round(cx, cy, cw, ch, C_PANEL);
    for (int i = 0; i < NMENU; i++) {
        int row = 11 + i * 2, y = ROWY(row);
        int dis = i == 0 && !has_auto;
        int sel = U.menu_sel == i;
        if (sel) {
            gfx_round(cx + 4, y - 3, cw - 8, CH + 5, C_SEL);
            gfx_fill(cx + 4, y - 1, 3, CH + 1, C_HI);
            gfx_text_px(cx + cw - 16, y, ">", C_HI, -1);
        }
        if (!dis) ui_hit(cx / CW + 1, row, cw / CW - 1, i, menu_pick);
        gfx_text_px(cx + 14, y, MENU[i], dis ? C_DARK : sel ? C_HI : C_FG, -1);
        if (i == 0 && has_auto) {
            char m[20]; fmt_money(m, e);            /* what the autosave is worth */
            char *dot = strrchr(m, '.'); if (dot) *dot = 0;
            gfx_text_px(cx + cw - 22 - (int)strlen(m) * CW, y, m, C_DIM, -1);
        }
    }
    if (!plat_fs_ready()) gfx_text(4, 23, "Save folder not writable: you can play, not save.", C_ORANGE, -1);
    else if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(4, 23, U.msg, U.msg_col, -1);
    else if (has_auto) { char m[48]; snprintf(m, sizeof m, "Autosave: day %ld", (long)d + 1); gfx_text((COLS - (int)strlen(m)) / 2, 23, m, C_DIM, -1); }
    gfx_fill(0, ROWY(25) - 3, SCR_W, 1, C_DARK);
    draw_keys(1, 25, "Up/Dn:move Ent:select");
#ifdef PM_TOUCH
    gfx_text(36, 25, "for Android", C_DIM, -1);
#elif defined __EMSCRIPTEN__
    gfx_text(36, 25, "in your browser", C_DIM, -1);
#else
    gfx_text(36, 25, "for Windows", C_DIM, -1);
#endif
}

int key_menu(int k) {
    int32_t d; double e; uint32_t sd;
    int has_auto = slot_info(0, &d, &e, &sd);
    if (k == K_UP) { U.menu_sel = (U.menu_sel + NMENU - 1) % NMENU; if (U.menu_sel == 0 && !has_auto) U.menu_sel = NMENU - 1; return 1; }
    if (k == K_DOWN) { U.menu_sel = (U.menu_sel + 1) % NMENU; if (U.menu_sel == 0 && !has_auto) U.menu_sel = 1; return 1; }
    if (k == K_ESC && U.have_game) { U.screen = SCR_MARKET; return 1; }
    if (k != K_ENTER) return 0;
    switch (U.menu_sel) {
        case 0:
            if (has_auto) {
                cpu_boost(); int r = load_game(0);
                if (r > 0) {
                    U.have_game = 1; U.screen = SCR_MARKET; U.running = 0;
                    ui_msg(r == 2 ? C_ORANGE : C_UP, r == 2 ? "Autosave was edited outside the game" : "Welcome back. " CLOCK_KEY " to start the clock.");
                } else ui_msg(C_DN, "Could not read autosave.txt");
            }
            break;
        case 1:
            snprintf(U.ng_seed, sizeof U.ng_seed, "%lu", (unsigned long)(hash32(plat_ms() ^ 0xA5A5) % 1000000));
            U.ng.nstocks = CFG.stocks; U.ng.ncoins = CFG.coins; U.ng.nbrokers = CFG.brokers;
            U.ng_cash_i = CFG.start_cash; U.ng.cash = start_cash_value(CFG.start_cash);
            U.ng_sel = 0; U.screen = SCR_NEWGAME; break;
        case 2: scen_open(); break;
        case 3: U.have_game = 1; if (!G.magic) { NewGameOpts o = U.ng; o.seed = 1; world_new(&o); } U.screen = SCR_SAVES; break;
        case 4: U.screen = SCR_SETTINGS; U.set_sel = 0; U.set_scroll = 0; U.set_sd = 0; U.set_confirm = 0; break;
        case 5: if (!G.magic) { NewGameOpts o = U.ng; o.seed = 1; world_new(&o); } U.have_game = 1; help_open(-1); break;
    }
    return 1;
}

/* ================= new game ================= */
#define CASHES START_CASH
#define NCASH NUM_START_CASH

void scr_newgame(void) {
    ui_title("NEW GAME", NULL, 0);
    char c[20]; fmt_money(c, U.ng_cash_i == CASH_CUSTOM ? U.ng.cash : CASHES[U.ng_cash_i]);
    struct { const char *l; char v[24]; } f[6];
    f[0].l = "World seed";     snprintf(f[0].v, 24, "%s", U.ng_seed);
    f[1].l = "Starting cash";  snprintf(f[1].v, 24, "%s", c);
    f[2].l = "Stocks";         snprintf(f[2].v, 24, "%d", U.ng.nstocks);
    f[3].l = "Crypto coins";   snprintf(f[3].v, 24, "%d", U.ng.ncoins);
    f[4].l = "AI brokers";     snprintf(f[4].v, 24, "%d", U.ng.nbrokers);
    f[5].l = "START";          f[5].v[0] = 0;
    for (int i = 0; i < 6; i++) {
        int row = 3 + i * 2, sel = U.ng_sel == i;
        if (sel) hl_row(row, C_SEL);
        gfx_text(2, row, f[i].l, i == 5 ? C_UP : C_FG, -1);
        if (f[i].v[0]) gfx_textf(20, row, C_HI, -1, "< %s >", f[i].v);
    }
    gfx_text(0, 17, "Same seed + settings = same world.", C_DIM, -1);
    gfx_text(0, 18, "Type digits for the seed or cash. Left/Right.", C_DIM, -1);
    gfx_text(0, 19, "Enter on START. Esc back.", C_DIM, -1);
    draw_keys(0, 25, U.ng_sel == 1 ? "Up/Dn </>:change +-:custom Ent:start Esc:back" : "Up/Dn </>:change Ent:start Esc:back");
}

int key_newgame(int k) {
    if (k == K_UP) { if (U.ng_sel > 0) U.ng_sel--; return 1; }
    if (k == K_DOWN) { if (U.ng_sel < 5) U.ng_sel++; return 1; }
    if (k == K_ESC) { U.screen = SCR_MENU; return 1; }
    int d = k == K_RIGHT ? 1 : k == K_LEFT ? -1 : 0;
    switch (U.ng_sel) {
        case 0: {
            int n = (int)strlen(U.ng_seed);
            if (k >= '0' && k <= '9' && n < 9) { if (n == 1 && U.ng_seed[0] == '0') n = 0; U.ng_seed[n] = (char)k; U.ng_seed[n + 1] = 0; }
            else if (k == K_BS && n > 0) { U.ng_seed[n - 1] = 0; if (n == 1) strcpy(U.ng_seed, "0"); }
            else if (d) { unsigned long v = strtoul(U.ng_seed, NULL, 10) + d; snprintf(U.ng_seed, sizeof U.ng_seed, "%lu", v); }
            break;
        }
        case 1:
            if (k == '+' || k == '=' || k == '-') {   /* a custom amount: 1-2-5 steps */
                double v = ladder(U.ng_cash_i == CASH_CUSTOM ? U.ng.cash : CFG.custom_cash, k == '-' ? -1 : 1);
                U.ng_cash_i = CASH_CUSTOM; U.ng.cash = v < 1 ? 1 : v > CUSTOM_CASH_MAX ? CUSTOM_CASH_MAX : v;
            } else if (U.ng_cash_i == CASH_CUSTOM && ((k >= '0' && k <= '9') || k == K_BS)) {   /* type an amount */
                double v = k == K_BS ? floor(U.ng.cash / 10) : U.ng.cash * 10 + (k - '0');
                U.ng.cash = v > CUSTOM_CASH_MAX ? CUSTOM_CASH_MAX : v;
            } else if (k >= '0' && k <= '9') { U.ng_cash_i = CASH_CUSTOM; U.ng.cash = k - '0'; }
            else if (d) {
                U.ng_cash_i = (U.ng_cash_i + d + NCASH) % NCASH;
                if (U.ng_cash_i == CASH_CUSTOM) U.ng.cash = CFG.custom_cash;
            }
            break;
        case 2: U.ng.nstocks += d * (U.ng.nstocks >= 100 ? 10 : 2); if (U.ng.nstocks < 0) U.ng.nstocks = 0; if (U.ng.nstocks > MAX_STOCKS) U.ng.nstocks = MAX_STOCKS; break;
        case 3: U.ng.ncoins += d * (U.ng.ncoins >= 100 ? 10 : 1); if (U.ng.ncoins < 0) U.ng.ncoins = 0; if (U.ng.ncoins > MAX_COINS) U.ng.ncoins = MAX_COINS; break;
        case 4: U.ng.nbrokers += d * (U.ng.nbrokers >= 100 ? 10 : 2); if (U.ng.nbrokers < 0) U.ng.nbrokers = 0; if (U.ng.nbrokers > MAX_BROKERS) U.ng.nbrokers = MAX_BROKERS; break;
    }
    if (U.ng.nstocks == 0 && U.ng.ncoins < 2) {          /* a world needs something to trade */
        U.ng.ncoins = 2;
        ui_msg(C_DIM, "No stocks: at least 2 coins (1 is the stablecoin)");
    }
    if (k == K_ENTER) {
        U.ng.seed = (uint32_t)strtoul(U.ng_seed, NULL, 10);
        if (U.ng_cash_i != CASH_CUSTOM) U.ng.cash = CASHES[U.ng_cash_i];
        if (U.ng.cash < CUSTOM_CASH_MIN) U.ng.cash = CUSTOM_CASH_MIN;
        cpu_boost(); world_new(&U.ng);
        U.have_game = 1;
        U.screen = SCR_MARKET; U.msel = U.mscroll = 0; U.cur = 0;
        U.running = 0; U.speed = CFG.speed; U.custom_ms = 0;
        ui_msg(C_HI, "New world ready. Press " CLOCK_KEY " to start the clock.");
    }
    return 1;
}
