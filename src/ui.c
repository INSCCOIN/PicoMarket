/* UI core: frame loop, real-time clock, header, shared drawing helpers. */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "ui.h"

UI U;

/* x1 = one game hour every 2 real seconds; x100 is the fastest */
const char *const SPEED_TXT[NSPEED] = { "x0.25", "x0.5", "x1", "x1.5", "x2", "x3", "x4", "x6", "x8",
                                        "x12", "x16", "x20", "x30", "x50", "x100" };
static const uint16_t SPEED_X100[NSPEED] = { 25, 50, 100, 150, 200, 300, 400, 600, 800,
                                             1200, 1600, 2000, 3000, 5000, 10000 };

/* real milliseconds per game hour; U.custom_ms overrides the ladder (speed 3s, speed x7) */
uint32_t speed_ms(void) {
    if (U.custom_ms) return U.custom_ms;
    return SPEED_X100[U.speed] ? 200000u / SPEED_X100[U.speed] : 0;
}

void speed_label(char *o) {
    if (!U.custom_ms) { strcpy(o, SPEED_TXT[U.speed]); return; }
    if (U.custom_ms >= 1000) sprintf(o, "%.1fs/h", U.custom_ms / 1000.0);
    else sprintf(o, "x%.3g", floor(2000.0 / U.custom_ms * 20 + 0.5) / 20);
}

/* run game hours while paused, stopping early on an alert or stop that asks to pause */
static void handle_events(void);
void step_hours(int hours) {
    if (hours > HOURS_PER_DAY) cpu_boost();
    for (int i = 0; i < hours; i++) {
        sim_tick();
        int stop = (EV.flags & EV_PAUSE) && CFG.autopause;
        handle_events();
        if (stop) { char m[sizeof U.msg]; strcpy(m, U.msg); if (i + 1 < hours) ui_msg(C_ORANGE, "%s (stopped after %dh)", m, i + 1); break; }
    }
    U.running = 0;
}

void ui_msg(int col, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vsnprintf(U.msg, sizeof U.msg, fmt, ap);
    va_end(ap);
    U.msg_col = col;
    U.msg_until = plat_ms() + 6000; U.msg_seen = 0;
    U.dirty = 1;
}

int pct_color(float v) { return v > 0.00005f ? C_UP : (v < -0.00005f ? C_DN : C_DIM); }

void fmt_pct(char *b, float v) {
    double p = (double)v * 100;
    if (!isfinite(p)) p = 0;
    double a = fabs(p);
    if (a >= (WIDE ? 1e6 : 1e4)) { b[0] = p < 0 ? '-' : '+'; fmt_short(b + 1, a, 1); strcat(b, "%"); }
    else if (WIDE && a >= 1000) { int i = (int)(a + 0.5); sprintf(b, "%c%d,%03d%%", p < 0 ? '-' : '+', i / 1000, i % 1000); }
    else if (a >= 100) sprintf(b, WIDE ? "%+.1f%%" : "%+.0f%%", p);
    else sprintf(b, "%+.2f%%", p);
}

void hl_row(int row, int bg) { gfx_rows(row, 1, bg); }

void ui_goto_asset(int ai) {
    if (ai < 0 || ai >= G.nassets) return;
    U.cur = ai;
    U.screen = SCR_ASSET;
    U.dirty = 1;
}

/* list of assets for the market screen, filtered and sorted */
static float sort_key(int i) {
    const Asset *a = &G.a[i];
    switch (U.sort) {
        case SORT_CHG: return a->price / a->prev_close - 1;
        case SORT_MOM: {
            int k = bars_available(i) < 20 ? bars_available(i) : 20;
            if (k < 1) return 0;
            float c = bar_close(a, (G.hist_pos - k + HIST * 2) % HIST);
            return c > 0 ? a->price / c - 1 : 0;
        }
        case SORT_VOL: return a->vol_today * a->price;
        case SORT_CAP: return a->price * (a->crypto ? a->supply : a->shares);
        case SORT_PRICE: return a->price;
    }
    return -(float)i;
}
static float sort_val(int i) {
    float v = sort_key(i);
    return U.sort_rev ? -v : v;
}

/* ticker colours by kind, the same on every screen */
int asset_color(const Asset *a) {
    if (a->halted || a->distress) return C_ORANGE;
    return a->crypto ? C_CYAN : a->bond ? C_LIGHT : a->etf ? C_MAG : C_FG;
}

int asset_hidden(const Asset *a) {
    return (a->crypto && !CFG.f_crypto) || (a->bond && !CFG.f_bonds) || (a->etf && !CFG.f_etfs);
}

void step_asset(int dir, int stocks_only) {
    for (int n = 1; n <= G.nassets; n++) {
        int i = ((U.cur + dir * n) % G.nassets + G.nassets) % G.nassets;
        const Asset *a = &G.a[i];
        if (a->delisted || asset_hidden(a) || (stocks_only && !is_stock(a))) continue;
        U.cur = i;
        return;
    }
}

int visible_assets(int *out) {
    int n = 0;
    if (U.filter == F_WATCH) {
        for (int k = 0; k < G.nwatch; k++) if (!asset_hidden(&G.a[G.watch[k]])) out[n++] = G.watch[k];
    } else {
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->delisted) continue;
            if (U.filter == F_STOCKS && !is_stock(a)) continue;
            if (U.filter == F_CRYPTO && !a->crypto) continue;
            if (U.filter == F_BONDS && !a->bond) continue;
            if (U.filter == F_ETFS && !a->etf) continue;
            if (asset_hidden(a)) continue;
            out[n++] = i;
        }
    }
    if (U.sort != SORT_LIST) {
        for (int i = 1; i < n; i++) {
            int v = out[i]; float kv = sort_val(v); int j = i - 1;
            while (j >= 0 && sort_val(out[j]) < kv) { out[j + 1] = out[j]; j--; }
            out[j + 1] = v;
        }
    }
    return n;
}

/* ---------- charts ---------- */
/* bars since the asset listed (IPOs have a short history) */
int bars_available(int ai) {
    int n = G.hist_n;
    const Asset *a = &G.a[ai];
    if (a->listed_day >= 0) { int d = G.day - a->listed_day; if (d < n) n = d > 0 ? d : 0; }
    return n;
}

void bar_at(int ai, int k, int n, float *o, float *h, float *l, float *c) {
    /* k = 0..n-1, last bar is today's live bar */
    const Asset *a = &G.a[ai];
    if (k == n - 1) { *o = a->open; *h = a->hi; *l = a->lo; *c = a->price; return; }
    int back = n - 1 - k;
    int idx = (G.hist_pos - back + HIST * 4) % HIST;
    *o = bar_open(a, idx); *h = bar_hi(a, idx); *l = bar_lo(a, idx); *c = bar_close(a, idx);
}

void draw_chart(int x, int y, int w, int h, int ai, int days, int candles) {
    gfx_fill(x, y, w, h, C_PANEL);
    if (CFG.boxed) gfx_box(x, y, w, h, C_DARK);
    int n = days + 1;
    if (n > bars_available(ai) + 1) n = bars_available(ai) + 1;
    if (n < 2) { gfx_text_px(x + 4, y + 4, "New listing: history builds daily", C_DIM, -1); return; }
    float lo = 1e30f, hi = -1e30f;
    for (int k = 0; k < n; k++) {
        float o, hh, ll, c; bar_at(ai, k, n, &o, &hh, &ll, &c);
        if (ll < lo) lo = ll;
        if (hh > hi) hi = hh;
    }
    const Asset *a = &G.a[ai];
    if (G.reveal) { if (a->fair < lo) lo = a->fair; if (a->fair > hi) hi = a->fair; }
    if (hi <= lo) { hi = lo * 1.01f + 1e-6f; lo *= 0.99f; }
    float pad = (hi - lo) * 0.06f; hi += pad; lo -= pad;
    int ih = h - 2;
#define YOF(v) (y + 1 + (int)((hi - (v)) / (hi - lo) * (ih - 1)))
    /* gridlines */
    for (int g = 1; g < 4; g++) gfx_fill(x, y + h * g / 4, w, 1, C_DARK);
    if (G.reveal) {
        int fy = YOF(a->fair);
        for (int xx = x; xx < x + w; xx += 4) gfx_fill(xx, fy, 2, 1, C_MAG);
    }
    int lastx = -1, lasty = 0;
    for (int k = 0; k < n; k++) {
        float o, hh, ll, c; bar_at(ai, k, n, &o, &hh, &ll, &c);
        int x0 = x + 1 + (int)((long)k * (w - 3) / n);
        int x1 = x + 1 + (int)((long)(k + 1) * (w - 3) / n) - 1;
        int col = c >= o ? C_UP : C_DN;
        if (candles && x1 - x0 >= 2) {
            int mid = (x0 + x1) / 2;
            gfx_line(mid, YOF(hh), mid, YOF(ll), col);
            int yo = YOF(o), yc = YOF(c);
            int top = yo < yc ? yo : yc, bot = yo < yc ? yc : yo;
            gfx_fill(x0 + 1 - (x1 - x0 > 3 ? 0 : 1) + 0, top, x1 - x0 - (x1 - x0 > 3 ? 1 : 0), bot - top + 1, col);
        } else {
            int cx = (x0 + x1) / 2, cy = YOF(c);
            if (lastx >= 0) gfx_line(lastx, lasty, cx, cy, C_CYAN);
            lastx = cx; lasty = cy;
        }
    }
    char b1[16], b2[16];
    fmt_price(b1, hi - pad); fmt_price(b2, lo + pad);
    gfx_text_px(x + 2, y + 1, b1, C_DIM, C_BG);
    gfx_text_px(x + 2, y + h - CH, b2, C_DIM, C_BG);
    /* the mouse over it: a line on that day and its numbers in a box */
    if (ui_hover(x, y, w, h) && w > 3) {
        int k = (ui_mx - x - 1) * n / (w - 3);
        if (k < 0) k = 0;
        if (k > n - 1) k = n - 1;
        float o, hh, ll, c; bar_at(ai, k, n, &o, &hh, &ll, &c);
        int back = n - 1 - k;
        float pc = 0;
        if (k > 0) { float po, ph, pl, pcl; bar_at(ai, k - 1, n, &po, &ph, &pl, &pcl); pc = pcl > 0 ? c / pcl - 1 : 0; }
        int cx = x + 1 + (int)(((long)k * (w - 3) + (long)(w - 3) / 2) / n);
        for (int yy = y + 1; yy < y + h - 1; yy += 3) gfx_pixel(cx, yy, C_LIGHT);
        gfx_fill(cx - 1, YOF(c) - 1, 3, 3, C_FG);
        char d[24], p1[16], p2[16], t[64];
        if (back == 0) strcpy(d, "Today"); else fmt_date(d, G.day - back, -1);
        fmt_price(p1, c); fmt_pct(p2, pc);
        int tl = snprintf(t, sizeof t, "%s  %s ", d, p1);
        int bw = (tl + (int)strlen(p2)) * CW + 4;
        int bx = cx + 6; if (bx + bw > x + w) bx = cx - 6 - bw; if (bx < x) bx = x;
        int by = y + CH + 2;
        gfx_fill(bx, by, bw, CH + 2, C_BG); gfx_box(bx, by, bw, CH + 2, C_DIM);
        gfx_text_px(bx + 2, by + 1, t, C_FG, -1);
        gfx_text_px(bx + 2 + tl * CW, by + 1, p2, pct_color(pc), -1);
    }
#undef YOF
}

/* line chart of a ring buffer aligned with the global history */
void draw_series(int x, int y, int w, int h, const float *ring, const double *dring, int n, int color) {
    gfx_fill(x, y, w, h, C_PANEL);
    if (CFG.boxed) gfx_box(x, y, w, h, C_DARK);
    if (n > G.hist_n) n = G.hist_n;
    if (n < 2) return;
    double lo = 1e300, hi = -1e300;
    for (int k = 0; k < n; k++) {
        int idx = (G.hist_pos - n + k + HIST * 4) % HIST;
        double v = ring ? ring[idx] : dring[idx];
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (hi <= lo) { hi = lo + 1; lo -= 1; }
    int px = -1, py = 0;
    for (int k = 0; k < n; k++) {
        int idx = (G.hist_pos - n + k + HIST * 4) % HIST;
        double v = ring ? ring[idx] : dring[idx];
        int cx = x + 1 + (int)((long)k * (w - 3) / (n - 1));
        int cy = y + 1 + (int)((hi - v) / (hi - lo) * (h - 3));
        if (px >= 0) gfx_line(px, py, cx, cy, color);
        px = cx; py = cy;
    }
}

/* ---------- header / footer ---------- */
static void no_cents(char *e) {
    char *dot = strrchr(e, '.');
    if (dot && dot[1] >= '0' && dot[1] <= '9' && strlen(e) > 8) *dot = 0;
}

/* ---------- hubs: five groups of screens, each with its sub-pages ----------
 * A sub-page is a screen, plus the portfolio's review mode for "Review". */
typedef struct { const char *name; int scr; int an; } SubPage;
typedef struct { const char *name; char key; int n; SubPage p[4]; } Hub;
static const Hub HUBS[] = {
    { "Mkt", '1', 2, { { "List", SCR_MARKET, 0 }, { "Heat", SCR_HEAT, 0 } } },
    { "Ast", '2', 2, { { "Quote", SCR_ASSET, 0 }, { "Chart", SCR_CHART, 0 } } },
    { "Me",     '3', 3, { { "Port", SCR_PORT, 0 }, { "Ord", SCR_ORDERS, 0 }, { "Rev", SCR_PORT, 2 } } },
    { "World",  '4', 3, { { "News", SCR_NEWS, 0 }, { "Eco", SCR_MACRO, 0 }, { "Brk", SCR_BROKERS, 0 } } },
    { "Desk",   '5', 2, { { "FutFX", SCR_DERIV, 0 }, { "Log", SCR_LOG, 0 } } },
    { "Opt",    '6', 1, { { "", SCR_OPTIONS, 0 } } },
    { "Bank",   '7', 1, { { "", SCR_BANK, 0 } } },
    { "Save",   '0', 1, { { "", SCR_SAVES, 0 } } },
};
#define NHUBS (int)(sizeof HUBS / sizeof HUBS[0])
static int hub_last[NHUBS];

/* where the open screen sits: hub and sub-page, or -1 */
static int hub_of(int *sub) {
    for (int h = 0; h < NHUBS; h++)
        for (int i = 0; i < HUBS[h].n; i++) {
            const SubPage *p = &HUBS[h].p[i];
            if (p->scr != U.screen) continue;
            if (p->scr == SCR_PORT && (p->an == 2) != (U.port_an == 2)) continue;
            if (sub) *sub = i;
            return h;
        }
    return -1;
}
static int sub_ok(const SubPage *p) {
    if (p->scr == SCR_BROKERS) return CFG.f_leaders;
    if (p->scr == SCR_DERIV) return CFG.f_futures;
    if (p->scr == SCR_OPTIONS) return CFG.f_options && U.have_game && is_stock(&G.a[U.cur]);
    return 1;
}
static void open_sub(int h, int i) {
    const SubPage *p = &HUBS[h].p[i];
    U.screen = p->scr;
    if (p->scr == SCR_PORT) U.port_an = p->an;
    hub_last[h] = i;
}
/* a hub key: open the hub where it was left; again steps to its next sub-page */
static void hub_key(int h) {
    int sub = 0, cur = hub_of(&sub);
    int i = cur == h ? sub + 1 : hub_last[h];
    for (int t = 0; t < HUBS[h].n; t++, i++) {
        i %= HUBS[h].n;
        if (sub_ok(&HUBS[h].p[i])) { open_sub(h, i); return; }
    }
    if (HUBS[h].p[0].scr == SCR_OPTIONS && CFG.f_options) ui_msg(C_DIM, "Options are on stocks: open one first");
    else ui_msg(C_DIM, "That page is off in Settings");
}

int ui_mx = -1, ui_my = -1, ui_drag_x0 = -1;
typedef struct { short x, y, w, h; } Zone;
static Zone zones[32];
static int nzones;
int ui_hover(int x, int y, int w, int h) {
    x += gfx_off_x(); y += gfx_off_y();
    if (nzones < 32) zones[nzones++] = (Zone){ (short)x, (short)y, (short)w, (short)h };
    return ui_mx >= x && ui_mx < x + w && ui_my >= y && ui_my < y + h;
}
static int in_zone(int x, int y) {
    for (int i = 0; i < nzones; i++)
        if (x >= zones[i].x && x < zones[i].x + zones[i].w && y >= zones[i].y && y < zones[i].y + zones[i].h) return 1;
    return 0;
}
typedef struct { short x0, x1, y; int id; HitFn cb; } Hit;   /* frame pixels */
static Hit hits[400];
static int nhits;
void ui_hit(int c0, int row, int w, int id, HitFn cb) {
    int x = c0 * CW + gfx_off_x(), y = ROWY(row) + gfx_off_y();
    if (nhits < 400) hits[nhits++] = (Hit){ (short)x, (short)(x + w * CW), (short)y, id, cb };
}

/* keys drawn as keycaps: a click sends the key, even into an open entry.
 * KC_GLOBAL marks keys that skip the screen's own keys (M is a menu key on
 * the market but moving averages on the chart). */
#define KC_GLOBAL 0x10000
typedef struct { short x0, x1, y; int key; } KeyCap;
static KeyCap kcap[160];
static int nkcap;
void ui_keycap(int x, int y, int w, int key) {
    x += gfx_off_x(); y += gfx_off_y();
    if (nkcap < 160 && key) kcap[nkcap++] = (KeyCap){ (short)x, (short)(x + w), (short)y, key };
}
/* what a keycap label sends: "Ent", "Up", "Dn", "<", "B", "F5", "Spc" ... */
static int key_named(const char *w, int n) {
    static const struct { const char *s; int k; } N[] = {
        { "Up", K_UP }, { "Dn", K_DOWN }, { "Down", K_DOWN }, { "PgUp", K_PGUP }, { "PgDn", K_PGDN },
        { "Left", K_LEFT }, { "Right", K_RIGHT }, { "<", K_LEFT }, { ">", K_RIGHT }, { "Ent", K_ENTER },
        { "Enter", K_ENTER }, { "Esc", K_ESC }, { "Spc", ' ' }, { "Space", ' ' }, { "Backspace", K_BS },
        { "Bksp", K_BS }, { "Tab", K_TAB }, { "F1", K_F1 }, { "F2", K_F2 }, { "F3", K_F3 }, { "F4", K_F4 },
        { "F5", K_F5 }, { "F6", K_F6 }, { "F7", K_F7 }, { "F8", K_F8 }, { "F9", K_F9 }, { "F10", K_F10 }, { "F12", K_F12 } };
    for (unsigned i = 0; i < sizeof N / sizeof *N; i++) if ((int)strlen(N[i].s) == n && !strncmp(N[i].s, w, n)) return N[i].k;
    if (n == 1) return w[0] >= 'A' && w[0] <= 'Z' ? w[0] + 32 : (unsigned char)w[0];
    return 0;
}
/* a keycap label at column col: "B/S/H/C", "Up/Dn", "</>", "+-" become one click area per key */
static void keycap_token(int col, int y, const char *s, int n) {
    if (n == 2 && s[0] == '+' && s[1] == '-') { ui_keycap(col * CW, y, CW, '+'); ui_keycap((col + 1) * CW, y, CW, '-'); return; }
    int i = 0;
    while (i < n) {
        int j = i; while (j < n && !(s[j] == '/' && j > i)) j++;
        int k = key_named(s + i, j - i);
        if (k) ui_keycap((col + i) * CW, y, (j - i) * CW + 1, k);
        i = j + 1;
    }
}

/* where the tabs were drawn, for the mouse: columns [c0, c1) */
typedef struct { short c0, c1, hub, sub; } TabHit;
static TabHit tab_hit[24];
static int tab_n;

/* ticks (game hours) a second, measured over the last second */
static double tps_now;
static int tps_ok, tps_count;
static uint32_t tps_t0;

void draw_header(void) {
    gfx_fill(0, 0, SCR_W, ROWY(0) + CH, C_BAR);   /* up to the top edge, no underline */
    /* the items the settings ask for, left to right */
    enum { NI = 6 };
    char txt[NI][28]; int col[NI]; int n = 0, used = 0;
    double eq = equity_of(0);
    if (CFG.hdr_date && CFG.date_fmt != DATE_HIDDEN) { fmt_date(txt[n], G.day, G.hour); col[n++] = C_FG; }
    if (CFG.hdr_speed) { if (U.running) speed_label(txt[n]); else strcpy(txt[n], "PAUSE"); col[n++] = U.running ? C_UP : C_ORANGE; }
    if (CFG.hdr_cash) { char m[24]; fmt_money(m, G.acc[0].cash); no_cents(m); snprintf(txt[n], 28, "C:%s", m); col[n++] = C_LIGHT; }
    if (CFG.hdr_equity) { fmt_money(txt[n], eq); no_cents(txt[n]); col[n++] = C_FG; }
    if (CFG.hdr_daypl) {
        double d = eq - G.acc[0].eq_prev; char m[24]; fmt_money(m, d < 0 ? -d : d); no_cents(m);
        snprintf(txt[n], 28, "%s%s", d < 0 ? "-" : "+", m); col[n++] = pct_color((float)d);
    }
    if (CFG.hdr_return) { fmt_pct(txt[n], (float)(eq / G.start_cash - 1)); col[n++] = pct_color((float)(eq / G.start_cash - 1)); }
    /* the right end: game hours a second now / what the speed asks for */
    char tps[32];
    {
        uint32_t ms = speed_ms();
        double want = U.running ? (ms ? 1000.0 / ms : 0) : 0;
        if (U.custom_ms) want = U.running ? 1000.0 / U.custom_ms : 0;
        snprintf(tps, sizeof tps, want >= 10 || tps_now >= 10 ? "%.0f/%.0f tps" : "%.1f/%.1f tps", tps_now, want);
        tps_ok = !U.running || tps_now >= want * 0.85;
    }
    int right = COLS - (int)strlen(tps) - 2;
    for (int i = 0; i < n; i++) used += (int)strlen(txt[i]) + 1;
    int c = 0, y0 = ROWY(0);
    /* the logo: a badge in the accent colour */
    const char *logo = used + 4 <= right ? "PM" : NULL;   /* always the short logo */
    if (logo) {
        int lw = (int)strlen(logo);
        gfx_round(0, y0, lw * CW + 3, CH - 1, C_HI);
        gfx_text_px(2, y0, logo, C_BG, -1);
        c = lw + 1;
    }
    /* spread what is left so the bar does not look crowded */
    int gap = n > 1 ? (right - c - used + n) / n : 1;
    if (gap < 1) gap = 1;
    if (gap > 3) gap = 3;
    int speed_i = CFG.hdr_date && CFG.date_fmt != DATE_HIDDEN ? 1 : 0;
    for (int i = 0; i < n; i++) {
        int w = (int)strlen(txt[i]);
        if (c + w > right) break;
        if (CFG.hdr_speed && i == speed_i) {   /* the clock: a pill, orange when paused */
            gfx_round(c * CW, y0 + 1, w * CW + 3, CH - 3, U.running ? C_UPBG : C_ORANGE);
            ui_keycap(c * CW, y0, w * CW + 3, ' ' | KC_GLOBAL);   /* a click starts or stops the clock */
            gfx_text_px(c * CW + 2, y0, txt[i], U.running ? C_UP : C_BG, -1);
        } else gfx_text(c, 0, txt[i], col[i], C_BAR);
        if (i + 1 < n && gap >= 2) gfx_fill((c + w) * CW + gap * CW / 2 + 1, y0 + 2, 1, CH - 5, C_DARK);
        c += w + gap;
    }
    gfx_text(COLS - (int)strlen(tps) - (WIDE ? 1 : 0), 0, tps, !U.running ? C_DIM : tps_ok ? C_UP : C_ORANGE, C_BAR);

    gfx_rows(1, 1, C_PANEL);
    c = 0;
    int sub = 0, cur = hub_of(&sub);
    if (cur < 0) cur = U.screen == SCR_GOAL || U.screen == SCR_HELP || U.screen == SCR_ADMIN ? -1 : 0;
    /* every hub screen: the other hubs show just their number */
    int subw = 0, full = 0;
    if (cur >= 0 && HUBS[cur].n > 1) for (int i = 0; i < HUBS[cur].n; i++) subw += (int)strlen(HUBS[cur].p[i].name) + 1;
    for (int h = 0; h < NHUBS; h++) full += (int)strlen(HUBS[h].name) + 2;
    int compact = cur >= 0; (void)full;
    tab_n = 0;
    for (int h = 0; h < NHUBS; h++) {
        const char *nm = compact && h != cur ? "" : HUBS[h].name;
        int on = h == cur, len = (int)strlen(nm) + 1, x = c * CW, y = ROWY(1);
        char d[2] = { HUBS[h].key, 0 };
        if (on) {
            gfx_round(x, y, len * CW + 3, CH - 1, C_HI);
            gfx_text_px(x + 1, y, d, C_BG, -1);
            gfx_text_px(x + 1 + CW, y, nm, C_BG, -1);
        } else {
            gfx_text_px(x + 1, y, d, C_HI, -1);
            gfx_text_px(x + 1 + CW, y, nm, C_DIM, -1);
        }
        /* the tour points at the hub it asks for */
        if (!on && CFG.tour && ((U.tour_step == 2 && h == 3) || (U.tour_step == 3 && h == 2))) {
            gfx_fill(x, y + CH - 2, len * CW + 2, 2, C_HI);
            gfx_text_px(x + 1 + CW, y, nm, C_FG, -1);
        }
        tab_hit[tab_n++] = (TabHit){ (short)c, (short)(c + len + 1), (short)h, -1 };
        c += len + 1;
    }
    /* the open hub's sub-pages, right-aligned: the open one bright, the rest dim */
    if (cur >= 0 && HUBS[cur].n > 1) {
        int w = 0;
        for (int i = 0; i < HUBS[cur].n; i++) w += (int)strlen(HUBS[cur].p[i].name) + 1;
        int x0 = COLS - w;
        if (x0 >= c) {
            gfx_fill((x0 - 1) * CW, ROWY(1) + 2, 1, CH - 4, C_DARK);
            for (int i = 0; i < HUBS[cur].n; i++) {
                const SubPage *p = &HUBS[cur].p[i];
                int on = i == sub;
                if (on) gfx_fill(x0 * CW, ROWY(1) + CH - 2, (int)strlen(p->name) * CW, 1, C_HI);
                gfx_text(x0, 1, p->name, on ? C_FG : sub_ok(p) ? C_DIM : C_DARK, -1);
                if (tab_n < 24) tab_hit[tab_n++] = (TabHit){ (short)x0, (short)(x0 + (int)strlen(p->name)), (short)cur, (short)i };
                x0 += (int)strlen(p->name) + 1;
            }
        }
    }
    if (CFG.boxed) {
        gfx_fill(0, ROWY(1) + (CFG.tabs_bottom ? 0 : CH - 1), SCR_W, 1, C_DARK);
        gfx_fill(0, ROWY(R_STAT) - 1, SCR_W, 1, C_DARK);
    }
}

/* the title band of a full-screen page: the band reaches the top edge, the
 * title sits in an accent badge, an optional note follows in a quieter colour */
void ui_title(const char *title, const char *note, int note_col) {
    gfx_fill(0, 0, SCR_W, ROWY(0) + CH, C_BAR);
    gfx_fill(0, ROWY(0) + CH - 1, SCR_W, 1, C_HI);
    int w = (int)strlen(title);
    gfx_round(0, ROWY(0) - 1, w * CW + 5, CH - 1, C_HI);
    gfx_text_px(3, ROWY(0) - 1, title, C_BG, -1);
    if (note && note[0]) gfx_text_px((w + 2) * CW, ROWY(0) - 1, note, note_col, -1);
}

/* the key line: keys drawn as small keycaps, what they do in a quieter colour.
 * "Ent:open" is a key and its action; a word with no lower-case letters ("V",
 * "B/S", "</>") or a key name (Up/Dn, Esc...) is a key on its own. */
static int is_key_word(const char *w, int n) {
    static const char *NAMES[] = { "Up/Dn", "Arrows", "Esc", "Spc", "Ent", "Enter", "Up/Down", "PgUp/PgDn",
                                   "Left/Right", "Backspace", "Tab" };
    for (unsigned k = 0; k < sizeof NAMES / sizeof *NAMES; k++)
        if ((int)strlen(NAMES[k]) == n && !strncmp(NAMES[k], w, n)) return 1;
    if (n == 1 && w[0] == '/') return 0;           /* "a / b": a separator, not a key */
    for (int i = 0; i < n; i++) if (w[i] >= 'a' && w[i] <= 'z') return 0;
    return 1;
}
static char hint_line[480];              /* every hint drawn this frame, for the touch buttons */
static int hint_n;
void draw_keys(int col, int row, const char *s) {
    int y = ROWY(row);
    { int l = (int)strlen(s); if (hint_n + l + 2 < (int)sizeof hint_line) { memcpy(hint_line + hint_n, s, (size_t)l); hint_n += l; hint_line[hint_n++] = '\n'; hint_line[hint_n] = 0; } }
    while (*s && col < COLS) {
        if (*s == ' ') { s++; col++; continue; }
        int n = 0; while (s[n] && s[n] != ' ') n++;
        int k = 0; while (k < n && s[k] != ':') k++;
        int key = k < n ? k : (is_key_word(s, n) ? n : 0);
        if (key) {
            int hx = ui_mx - gfx_off_x(), hy = ui_my - gfx_off_y();
            int hov = hx >= col * CW && hx < (col + key) * CW + 1 && hy >= y && hy < y + CH;
            gfx_round(col * CW, y + 1, key * CW + 1, CH - 2, hov ? C_SEL : C_DARK);
            if (hov) ui_hover(col * CW, y, key * CW + 1, CH);
            keycap_token(col, y, s, key);
        }
        for (int i = 0; i < n && col + i < COLS; i++) {
            if (i == k && k < n) continue;                /* the ':' becomes a gap */
            gfx_char_px((col + i) * CW + 1, y, s[i], i < key ? C_FG : C_DIM, -1);
        }
        col += n;
        s += n;
    }
}

/* ---------- the status bar: what you are worth and what is at risk, on every screen ---------- */
static void kfmt(char *o, double v) {
    const char *sg = v < 0 ? "-" : ""; double a = v < 0 ? -v : v;
    if (a >= 1e6) { fmt_short(o, v, 2); (void)sg; return; }
    else if (a >= 1e4) sprintf(o, "%s%.0fK", sg, a / 1e3);
    else sprintf(o, "%s%.0f", sg, a);
}
static int sb_item(int c, const char *label, const char *val, int vc) {
    if (c + (int)strlen(label) + (int)strlen(val) > COLS) return c;   /* skip what does not fit */
    gfx_text(c, R_STAT, label, C_DIM, -1);
    c += (int)strlen(label);
    gfx_text(c, R_STAT, val, vc, -1);
    c += (int)strlen(val);
    gfx_fill(c * CW + CW / 2, ROWY(R_STAT) + 2, 1, CH - 4, C_DARK);   /* a thin divider in a one-column gap */
    return c + 1;
}
/* a warning stays up while paused, until a key is pressed; the rest time out
 * so the status bar comes back */
static int msg_sticky(void) { return !U.running && (U.msg_col == C_ORANGE || U.msg_col == C_DN) && !U.msg_seen; }
/* the first-game tour: five steps, each done by doing it */
static const char *const TOUR[] = {
    "TOUR 1/5: " CLOCK_KEY " starts the clock (+/- speed)",
    "TOUR 2/5: pick a stock, Enter, then B to buy",
    "TOUR 3/5: press 4 for World: news and economy",
    "TOUR 4/5: press 7 for the Banks: save, borrow",
    "TOUR 5/5: F5 quick-saves. F1 is help anytime",
};
static int tour_on(void) {
    if (!CFG.tour || !U.have_game) return 0;
    int s = U.tour_step, done = 0;
    if (s == 0) done = U.running;
    else if (s == 1) { for (int i = 0; i < G.nassets && !done; i++) done = G.ppos[i] != 0; }
    else if (s == 2) done = U.screen == SCR_NEWS || U.screen == SCR_MACRO;
    else if (s == 3) done = U.screen == SCR_BANK;
    else if (s == 4) done = U.tour_saved;
    if (done) {
        if (++U.tour_step >= (int)(sizeof TOUR / sizeof *TOUR)) {
            CFG.tour = 0; settings_save();
            ui_msg(C_UP, "Tour done. Type tour to see it again.");
            return 0;
        }
    }
    return 1;
}
static void status_bar(int y) {
    if (tour_on()) {
        gfx_fill(0, y, SCR_W, CH, C_SEL);
        gfx_fill(0, y + 1, 3, CH - 2, C_HI);
        gfx_text_px(5, y, TOUR[U.tour_step], C_HI, -1);
        return;
    }
    gfx_fill(0, y, SCR_W, CH, C_PANEL);
    char v[24], w[32];
    double eq = equity_of(0);
    float ret = G.start_cash > 0 ? (float)(eq / G.start_cash - 1) : 0;
    int c = 0;
    kfmt(v, eq); c = sb_item(c, "NET ", v, ret >= 0 ? C_UP : C_DN);
    kfmt(v, G.acc[0].cash); c = sb_item(c, "CASH ", v, G.acc[0].cash < 0 ? C_DN : C_FG);
    if (bank_debt() > 0) { kfmt(v, bank_debt()); snprintf(w, sizeof w, "%s %s", v, credit_name(credit_grade())); c = sb_item(c, "LOAN ", w, C_ORANGE); }
    double sv = short_value(0);
    if (sv > 0) {
        float m = (float)(eq / sv);   /* a call comes below 30% */
        if (m >= 1) strcpy(w, "OK"); else snprintf(w, sizeof w, "%.0f%%", m * 100);
        c = sb_item(c, "MGN ", w, m < 0.45f ? C_DN : m < 0.8f ? C_ORANGE : C_FG);
    }
    if (bank_debt() > 0 && eq < bank_debt() / 2) c = sb_item(c, "", "LOAN RISK", C_DN);
    if (bank_deposits() > 0) { kfmt(v, bank_deposits()); c = sb_item(c, "DEP ", v, C_FG); }
    if (G.idx_base > 0) {
        float px = (float)(1000.0 * index_value(0) / G.idx_base);
        float prev = G.hist_n ? G.idx_hist[(G.hist_pos - 1 + HIST) % HIST] : 0;
        float d = prev > 0 ? px / prev - 1 : 0;
        snprintf(w, sizeof w, "%.0f %+.1f%%", px, d * 100);
        c = sb_item(c, "PX ", w, pct_color(d));
    }
}

static void draw_footer(void) {
    gfx_rows(R_STAT, 2, C_BG);
    int y = ROWY(R_STAT);
    if (U.msg[0] && (plat_ms() < U.msg_until || msg_sticky())) {
        /* a message: tinted band with a marker in its colour */
        gfx_fill(0, y, SCR_W, CH, U.msg_col == C_ORANGE || U.msg_col == C_DN ? C_DNBG : U.msg_col == C_UP ? C_UPBG : C_PANEL);
        gfx_fill(0, y + 1, 3, CH - 2, U.msg_col);
        gfx_text_px(5, y, U.msg, U.msg_col == C_DIM ? C_FG : U.msg_col, -1);
    } else status_bar(y);
    if (U.cmd_on) { cmd_draw(); return; }
    static const char *hints[NUM_SCR] = {
        "Ent:open B/S/H/C T:filter O:sort V W Q:heat",
        "</> [ ] V B/S/H/C A:alert G:chart O:options",
        "Up/Dn Ent X:close A:analytics R:review",
        "Up/Dn X:cancel E:amend Z:cancel all",
        "",
        "Up/Dn:scroll F:this asset only",
        "Up/Dn:scroll T:your trades / market tape",
        "V: sectors / yield curve / calendar",
        "Up/Dn: broker holdings",
        "Up/Dn Ent:load S:save D:delete N:new",
    };
    const char *h = U.screen < NUM_SCR ? hints[U.screen]
                  : U.screen == SCR_CHART ? (WIDE ? "</>:day [ ]:range V:candle M:avg P:save PNG  Mouse: hover a day, wheel or drag to zoom  Esc" : "</>:day [ ]:range V:candle M:avg P:png Esc")
                  : U.screen == SCR_OPTIONS ? "Up/Dn </>:call/put [ ]:expiry Ent:how many"
                  : U.screen == SCR_HEAT ? "Arrows Ent:open V:colour T:view B/S"
                  : U.screen == SCR_DERIV ? "Up/Dn [ ]:lot B:buy S:sell X:close F4"
                  : U.screen == SCR_HELP ? (U.hlist ? "Up/Dn Ent:read Esc:market" : "</>:topic Esc:topics F1:back")
                  : U.screen == SCR_ADMIN ? "</>:group Up/Dn Ent Esc" : "";
    draw_keys(0, R_KEYS, h);
    /* the right end: the clock, and on wide screens what else needs a key */
    const char *rk = WIDE ? "F12:actions F1:help F2:next day F5:save M:menu Spc +-" : "Spc +-";
    int k0 = nkcap, h0 = hint_n;
    draw_keys(COLS - (int)strlen(rk) - (WIDE ? 1 : 0), R_KEYS, rk);
    for (int i = k0; i < nkcap; i++) kcap[i].key |= KC_GLOBAL;
    hint_n = h0; hint_line[h0] = 0;   /* the clock keys have buttons of their own */
}

/* ---------- main loop ---------- */
void ui_init(void) {
    memset(&U, 0, sizeof U);
    settings_load();
    settings_apply();
    U.screen = SCR_MENU;
    U.speed = CFG.speed; U.custom_ms = 0;
    U.ch_range = 2; U.ch_ma = 1; U.op_qty = 1;
    U.confirm_slot = -1;
    U.range = 1;
    U.candles = 1;
    U.ng_cash_i = CFG.start_cash; U.ng.cash = start_cash_value(CFG.start_cash);
    U.ng.nstocks = CFG.stocks; U.ng.ncoins = CFG.coins; U.ng.nbrokers = CFG.brokers;
    U.dirty = 1;
    U.last_day_autosave = -1;
    int32_t d; double e; uint32_t s;
    d = 0; e = 0; s = 0;
    U.menu_sel = slot_info(0, &d, &e, &s) ? 0 : 1;
}

/* screens laid out for any grid; the rest draw at 320x320 and the platform
 * scales them up */
static int wide_screen(int s) {
    switch (s) {
        case SCR_MARKET: case SCR_ASSET: return 1;
        case SCR_PORT: return 1;
        case SCR_ORDERS: case SCR_LOG: case SCR_NEWS: case SCR_BROKERS: return 1;
        case SCR_MACRO: return 1;
        case SCR_HEAT: case SCR_CHART: case SCR_OPTIONS: case SCR_DERIV: case SCR_BANK: return 1;
        case SCR_SETTINGS: return !U.set_sd;
        case SCR_SAVES: case SCR_HELP: case SCR_ADMIN: case SCR_GOAL: return 1;
    }
    return 0;
}
static void draw(void) {
    gfx_use_full(wide_screen(U.screen));
    gfx_nsel = 0; tab_n = 0; nhits = 0; nzones = 0; nkcap = 0; hint_n = 0; hint_line[0] = 0;
    gfx_clear(C_BG);
    gfx_tabs_bottom = 0;
    if (U.screen == SCR_MENU) { scr_menu(); gfx_flush(0); return; }
    if (U.screen == SCR_NEWGAME) { scr_newgame(); gfx_flush(0); return; }
    if (U.screen == SCR_SCEN) { scr_scen(); gfx_flush(0); return; }
    if (U.screen == SCR_EDIT) { scr_edit(); gfx_flush(0); return; }
    if (U.screen == SCR_SETTINGS) { scr_settings(); gfx_flush(0); return; }
    gfx_tabs_bottom = CFG.tabs_bottom;
    draw_header();
    switch (U.screen) {
        case SCR_CHART: scr_chart(); break;
        case SCR_OPTIONS: scr_options(); break;
        case SCR_HEAT: scr_heat(); break;
        case SCR_DERIV: scr_deriv(); break;
        case SCR_GOAL: scr_goal(); break;
        case SCR_MARKET: scr_market(); break;
        case SCR_ASSET: scr_asset(); break;
        case SCR_PORT: scr_port(); break;
        case SCR_NEWS: scr_news(); break;
        case SCR_LOG: scr_log(); break;
        case SCR_ORDERS: scr_orders(); break;
        case SCR_BROKERS: scr_brokers(); break;
        case SCR_MACRO: scr_macro(); break;
        case SCR_SAVES: scr_saves(); break;
        case SCR_HELP: scr_help(); break;
        case SCR_ADMIN: scr_admin(); break;
        case SCR_BANK: scr_bank(); break;
    }
    draw_footer();
    if (U.t_on) { nhits = 0; hint_n = 0; ticket_draw(); }   /* the ticket is on top: only its clicks count */
    gfx_flush(0);
}

/* ---------- CPU speed ----------
 * Fixed: always the selected speed. Dynamic: 150 MHz (or the selected speed if
 * lower) when idle, the selected speed while the clock runs at x8 or faster and
 * for a few seconds after saves, loads and new worlds. */
static uint32_t boost_until;
void cpu_boost(void) {
    boost_until = plat_ms() + 4000;
    if (CFG.cpu_dynamic) plat_set_cpu_mhz(CPU_MHZ[CFG.cpu_speed]);
}

static void cpu_govern(void) {
    int sel = CPU_MHZ[CFG.cpu_speed], want = sel;
    if (CFG.cpu_dynamic) {
        int in_game = in_game_screen();
        uint32_t now = plat_ms();
        if (in_game && U.running && speed_ms() <= 250) boost_until = now + 2000;
        int base = sel < 150 ? sel : 150;
        want = (int32_t)(boost_until - now) > 0 ? sel : base;
    }
    if (want != plat_cpu_mhz()) plat_set_cpu_mhz(want);
}

/* writing a save can take a moment: say so first */
int ui_save(int slot) {
    if (!plat_fs_ready()) { ui_msg(C_DN, "Can't write the save folder"); return 0; }
    cpu_boost();
    journal_flush();
    ui_msg(C_HI, "Saving %s...", slot_file(slot));
    draw();
    int ok = save_game(slot) > 0;
    U.msg[0] = 0;
    if (!ok) plat_fs_rescan();
    return ok;
}

/* ---------- sound ---------- */
void game_sfx(int kind) {
    static uint32_t last, last_quiet;
    static int last_kind = -1;
    if (!CFG.sound) return;
    static const int *const ON[] = { &CFG.s_trade, &CFG.s_trade, &CFG.s_trade, &CFG.s_trade, &CFG.s_trade,
        &CFG.s_fill, &CFG.s_alert, &CFG.s_news, &CFG.s_bell, &CFG.s_bankrupt, &CFG.s_week, &CFG.s_month, &CFG.s_year };
    if (kind < 0 || kind > SFX_YEAR || !*ON[kind]) return;
    uint32_t now = plat_ms();
    if (kind == last_kind && now - last < 150) return;   /* one sound per order, not per fill */
    /* the bell and the calendar ticks are quiet and at most one a second, even at MAX speed */
    if (kind >= SFX_BELL && kind != SFX_BANKRUPT) {
        if (now - last_quiet < 1000) return;
        last_quiet = now;
    }
    last = now; last_kind = kind;
    int v = CFG.volume, q = v > 3 ? v / 3 : 1;
    switch (kind) {
        case SFX_BUY:      plat_tone(880, 45, v);  plat_tone(1320, 70, v); break;
        case SFX_SELL:     plat_tone(1320, 45, v); plat_tone(880, 70, v); break;
        case SFX_OPT_BUY:  plat_tone(660, 35, v);  plat_tone(990, 35, v); plat_tone(1480, 60, v); break;
        case SFX_OPT_SELL: plat_tone(1480, 35, v); plat_tone(990, 35, v); plat_tone(660, 60, v); break;
        case SFX_ERROR:    plat_tone(220, 140, v); break;
        case SFX_FILL:     plat_tone(1760, 30, v); plat_tone(0, 30, v); plat_tone(1760, 30, v); break;
        case SFX_ALERT:    plat_tone(1200, 90, v); plat_tone(0, 40, v); plat_tone(1600, 90, v); plat_tone(0, 40, v); plat_tone(1200, 90, v); break;
        case SFX_NEWS:     plat_tone(1050, 40, v); plat_tone(1400, 40, v); break;
        case SFX_BANKRUPT: plat_tone(440, 160, v); plat_tone(330, 160, v); plat_tone(220, 320, v); break;
        case SFX_BELL:     plat_tone(1568, 60, q); plat_tone(1175, 90, q); break;
        case SFX_WEEK:     plat_tone(2093, 18, q); break;
        case SFX_MONTH:    plat_tone(1568, 18, q); plat_tone(0, 40, q); plat_tone(2093, 18, q); break;
        case SFX_YEAR:     plat_tone(1047, 30, q); plat_tone(1319, 30, q); plat_tone(1568, 30, q); plat_tone(2093, 60, q); break;
    }
}

/* a setting changed: step off anything that is now hidden */
void features_changed(void) {
    if (!CFG.f_crypto && U.filter == F_CRYPTO) U.filter = F_ALL;
    if (!CFG.f_bonds && U.filter == F_BONDS) U.filter = F_ALL;
    if (!CFG.f_etfs && U.filter == F_ETFS) U.filter = F_ALL;
    if (!CFG.f_leaders && U.screen == SCR_BROKERS) U.screen = SCR_MARKET;
    if (!CFG.f_options && U.screen == SCR_OPTIONS) U.screen = SCR_ASSET;
    if (!CFG.f_futures && U.screen == SCR_DERIV) U.screen = SCR_MARKET;
    if (U.have_game && U.cur < G.nassets && asset_hidden(&G.a[U.cur])) {
        for (int i = 0; i < G.nassets; i++) if (!asset_hidden(&G.a[i]) && !G.a[i].delisted) { U.cur = i; break; }
        if (U.screen == SCR_CHART) U.screen = SCR_ASSET;
    }
    U.msel = U.mscroll = 0;
}

int in_game_screen(void) {
    return U.screen < NUM_SCR || U.screen == SCR_CHART || U.screen == SCR_OPTIONS ||
           U.screen == SCR_HEAT || U.screen == SCR_DERIV || U.screen == SCR_GOAL || U.screen == SCR_HELP || U.screen == SCR_ADMIN;
}

static int global_key(int k) {
    if (k == ' ') {
        U.running = !U.running;
        U.next_tick = plat_ms() + speed_ms();
        return 1;
    }
    if (k == '+' || k == '=') { if (U.custom_ms) U.custom_ms = 0; else if (U.speed < NSPEED - 1) U.speed++; U.running = 1; return 1; }
    if (k == '-' || k == '_') { if (U.custom_ms) U.custom_ms = 0; else if (U.speed > 0) U.speed--; return 1; }
    if (k == '.' && !U.running) { step_hours(1); return 1; }
    if (k == K_F2) { U.running = 0; step_hours(HOURS_PER_DAY); return 1; }
    if (k == K_F3) { U.running = 0; step_hours(HOURS_PER_DAY * 5); return 1; }
    if (k == ':' || k == K_TAB) { U.cmd_on = 1; U.cmd_len = 0; U.cmd[0] = 0; return 1; }
    if (k == '/') { U.cmd_on = 1; strcpy(U.cmd, "/"); U.cmd_len = 1; return 1; }   /* admin commands start with / */
    if (k == K_F5) {
        if (!plat_fs_ready()) { ui_msg(C_DN, "Can't write the save folder"); return 1; }
        int ok = ui_save(CFG.quick_slot);
        if (ok) U.tour_saved = 1;
        ui_msg(ok ? C_UP : C_DN, ok ? "Quick-saved to %s" : "Save to %s failed", slot_file(CFG.quick_slot));
        return 1;
    }
    if (k == K_F1) {   /* help about the screen you are on; F1 again goes back */
        if (U.screen == SCR_HELP) { U.screen = U.help_back; if (U.screen == SCR_PORT) U.port_an = U.help_an; return 1; }
        int pg = 10;
        switch (U.screen) {
            case SCR_MARKET: case SCR_ASSET: case SCR_ORDERS: case SCR_CHART: pg = 1; break;
            case SCR_OPTIONS: pg = 4; break;
            case SCR_PORT: pg = U.port_an == 2 ? 8 : 7; break;
            case SCR_MACRO: pg = 7; break;
            case SCR_BANK: pg = 11; break;
            case SCR_NEWS: pg = 5; break;
            case SCR_LOG: case SCR_SAVES: pg = 6; break;
            case SCR_HEAT: case SCR_DERIV: pg = 8; break;
            case SCR_GOAL: pg = 9; break;
            case SCR_BROKERS: pg = 0; break;
        }
        U.help_back = U.screen; U.help_an = U.port_an;
        help_open(pg); return 1;
    }
    if (k == K_F6) { U.screen = U.screen == SCR_GOAL ? SCR_MARKET : SCR_GOAL; return 1; }
    if (k == K_F4) {
        if (!CFG.f_futures) { ui_msg(C_DIM, "Futures & currencies are off in Settings"); return 1; }
        U.screen = U.screen == SCR_DERIV ? SCR_MARKET : SCR_DERIV; return 1;
    }
    /* F7-F10: the heatmap, the open asset's chart and options, the admin menu */
    if (k == K_F7) { U.screen = U.screen == SCR_HEAT ? SCR_MARKET : SCR_HEAT; return 1; }
    if (k == K_F8) { U.screen = U.screen == SCR_CHART ? SCR_ASSET : SCR_CHART; return 1; }
    if (k == K_F9) {
        if (!CFG.f_options) { ui_msg(C_DIM, "Options are off in Settings"); return 1; }
        if (!is_stock(&G.a[U.cur])) { ui_msg(C_DIM, "Options are on stocks: open one first"); return 1; }
        U.screen = U.screen == SCR_OPTIONS ? SCR_ASSET : SCR_OPTIONS; return 1;
    }
    if (k == K_F10) { if (U.screen == SCR_ADMIN && !menu_is_actions()) U.screen = SCR_MARKET; else admin_open(); return 1; }
    if (k == K_F12) { if (U.screen == SCR_ADMIN && menu_is_actions()) key_admin(K_ESC); else actions_open(NULL, NULL); return 1; }
    for (int h = 0; h < NHUBS; h++) if (k == HUBS[h].key) { hub_key(h); return 1; }
    if (k == K_ESC) { U.screen = SCR_MARKET; return 1; }
    if (k == 'm' || k == 'M') {
        U.running = 0;
        if (CFG.save_on_menu && plat_fs_ready()) ui_save(0);
        U.screen = SCR_MENU;
        return 1;
    }
    return 0;
}

static void handle_events(void) {
    if (EV.msg[0]) {
        ui_msg((EV.flags & EV_PAUSE) ? C_ORANGE : C_HI, "%s", EV.msg);
        EV.msg[0] = 0;
    }
    if (EV.flags & EV_PAUSE) {
        if (CFG.autopause) U.running = 0;
        EV.flags = 0;
    }
}

static void feed_key(int k) {
        U.dirty = 1;
        if (U.msg[0] && plat_ms() > U.msg_until) U.msg_seen = 1;
        if (U.screen == SCR_MENU) { key_menu(k); return; }
        if (U.screen == SCR_NEWGAME) { key_newgame(k); return; }
        if (U.screen == SCR_SCEN) { key_scen(k); return; }
        if (U.screen == SCR_EDIT) { key_edit(k); return; }
        if (U.screen == SCR_SETTINGS) { key_settings(k); return; }
        if (U.t_on) { ticket_key(k); handle_events(); return; }
        if (U.cmd_on) { cmd_key(k); handle_events(); return; }
        int used = 0;
        switch (U.screen) {
            case SCR_MARKET: used = key_market(k); break;
            case SCR_ASSET: used = key_asset(k); break;
            case SCR_PORT: used = key_port(k); break;
            case SCR_NEWS: used = key_news(k); break;
            case SCR_LOG: used = key_log(k); break;
            case SCR_ORDERS: used = key_orders(k); break;
            case SCR_BROKERS: used = key_brokers(k); break;
            case SCR_MACRO: used = key_macro(k); break;
            case SCR_SAVES: used = key_saves(k); break;
            case SCR_HELP: used = key_help(k); break;
            case SCR_ADMIN: used = key_admin(k); break;
            case SCR_BANK: used = key_bank(k); break;
            case SCR_CHART: used = key_chart(k); break;
            case SCR_OPTIONS: used = key_options(k); break;
            case SCR_HEAT: used = key_heat(k); break;
            case SCR_DERIV: used = key_deriv(k); break;
            case SCR_GOAL: used = key_goal(k); break;
        }
        if (!used) global_key(k);
        handle_events();
}

/* ---------- the mouse ----------
 * Wheel: up and down. Right button: Esc. Left button: a tab picks that page;
 * a row of a list moves the selection there, one step a frame, and a click on
 * the row already selected is Enter. */
static struct { int on, x, y, last_d, steps; } mclick;
static GRect *sel_at(int x) {
    GRect *best = NULL;
    for (int i = 0; i < gfx_nsel; i++)
        if (x >= gfx_sel[i].x && x < gfx_sel[i].x + gfx_sel[i].w) best = &gfx_sel[i];   /* the last drawn is on top */
    return best;
}
static int has_header(void) {
    return U.screen != SCR_MENU && U.screen != SCR_NEWGAME && U.screen != SCR_SCEN && U.screen != SCR_EDIT && U.screen != SCR_SETTINGS;
}
static int m_down, m_dx, m_dy;
static void mouse_event(int m, int x, int y) {
    int typing = U.t_on || U.cmd_on || U.op_entry;
    if (m == M_MOVE || m == M_LEAVE) {
        int was = in_zone(ui_mx, ui_my);
        if (m == M_LEAVE) { ui_mx = ui_my = -1; m_down = 0; ui_drag_x0 = -1; }
        else { ui_mx = x; ui_my = y; }
        if (m_down && ui_drag_x0 < 0 && abs(x - m_dx) > 4 && chart_mouse_in(m_dx, m_dy)) ui_drag_x0 = m_dx;
        if (was || in_zone(ui_mx, ui_my) || ui_drag_x0 >= 0) U.dirty = 1;
        return;
    }
    if (m == M_LEFT_UP) {
        if (ui_drag_x0 >= 0) { chart_mouse_drag(ui_drag_x0, x); U.dirty = 1; }
        m_down = 0; ui_drag_x0 = -1;
        return;
    }
    mclick.on = 0;
    if (!typing && (m == M_WHEEL_UP || m == M_WHEEL_DOWN) && chart_mouse_in(ui_mx, ui_my)) {
        chart_mouse_wheel(m == M_WHEEL_UP); U.dirty = 1; return;
    }
    if (m == M_WHEEL_UP || m == M_WHEEL_DOWN) {
        if (!typing) feed_key(m == M_WHEEL_UP ? K_UP : K_DOWN);
        return;
    }
    if (m == M_RIGHT) { feed_key(K_ESC); return; }
    if (m != M_LEFT) return;
    U.dirty = 1;
    for (int i = nkcap - 1; i >= 0; i--) {
        if (x < kcap[i].x0 || x >= kcap[i].x1 || y < kcap[i].y || y >= kcap[i].y + CH + 1) continue;
        int k = kcap[i].key;
        if (k & KC_GLOBAL) {   /* the clock, help, save, menu: whatever screen or entry is open */
            k &= ~KC_GLOBAL;
            if (k == 'm' || k == K_F12) { U.t_on = U.cmd_on = 0; U.op_entry = 0; }
            global_key(k); handle_events();
        }
        else feed_key(k);
        return;
    }
    if (has_header() && y >= ROWY(1) && y < ROWY(1) + CH) {
        /* a tab: go there directly (never as a typed digit), leaving any entry */
        int c = x / CW;
        for (int i = 0; i < tab_n; i++) {
            if (c < tab_hit[i].c0 || c >= tab_hit[i].c1) continue;
            int h = tab_hit[i].hub, want = tab_hit[i].sub, sub = 0;
            if (want < 0) {
                if (hub_of(&sub) == h) return;
                want = hub_last[h];
            }
            if (!sub_ok(&HUBS[h].p[want])) { ui_msg(C_DIM, "That page is not available here"); return; }
            U.t_on = U.cmd_on = 0; U.op_entry = U.op_typed = 0;
            open_sub(h, want); U.dirty = 1;
            return;
        }
        return;
    }
    if (U.t_on && !U.cmd_on) {   /* the ticket's own rows and buttons */
        for (int i = nhits - 1; i >= 0; i--)
            if (x >= hits[i].x0 && x < hits[i].x1 && y >= hits[i].y && y < hits[i].y + CH) { hits[i].cb(hits[i].id); U.dirty = 1; return; }
        return;
    }
    if (typing) return;   /* a click never sends or types anything into an open entry */
    if (chart_mouse_in(x, y)) { m_down = 1; m_dx = x; m_dy = y; return; }   /* the hover moved the cursor; a drag zooms */
    if (U.screen == SCR_HEAT && heat_click(x, y)) { U.dirty = 1; return; }
    for (int i = nhits - 1; i >= 0; i--) {
        if (x >= hits[i].x0 && x < hits[i].x1 && y >= hits[i].y && y < hits[i].y + CH) { hits[i].cb(hits[i].id); U.dirty = 1; return; }
    }
    GRect *s = sel_at(x);
    if (!s) return;
    if (y >= s->y && y < s->y + s->h) { feed_key(K_ENTER); return; }
    mclick.on = 1; mclick.x = x; mclick.y = y; mclick.last_d = 1 << 30; mclick.steps = 0;
}
/* after each frame: one step toward the clicked row */
static void mouse_step(void) {
    if (!mclick.on) return;
    GRect *s = sel_at(mclick.x);
    if (!s || ++mclick.steps > 200 || U.t_on || U.cmd_on || U.op_entry) { mclick.on = 0; return; }
    if (mclick.y >= s->y && mclick.y < s->y + s->h) { mclick.on = 0; return; }
    /* each step must bring the bar closer: a list that scrolls instead, or a
     * click outside the list, stops the walk */
    int d = mclick.y < s->y ? s->y - mclick.y : mclick.y - (s->y + s->h);
    if (d >= mclick.last_d) { mclick.on = 0; return; }
    mclick.last_d = d;
    feed_key(mclick.y < s->y ? K_UP : K_DOWN);
}

void ui_frame(void) {
    int k, got = 0, mx, my;
    while ((k = plat_key()) >= 0) { got = 1; mclick.on = 0; feed_key(k); }
    while ((k = plat_mouse(&mx, &my)) >= 0) {   /* moves all at once, anything else one a frame */
        got = 1; mouse_event(k, mx, my);
        if (k != M_MOVE) break;
    }
    if (mclick.on && !U.dirty) { mouse_step(); got = 1; }
    {   /* colour-blind chart colours apply while the chart is on screen */
        static int cb_on = 0;
        int want = U.screen == SCR_CHART && CFG.chart_pal == 2;
        if (want != cb_on) { cb_on = want; chart_colours(want); }
    }
    cpu_govern();
    uint32_t now = plat_ms();
    if (now - tps_t0 >= 1000) {
        double t = tps_count * 1000.0 / (now - tps_t0);
        if (t != tps_now) U.dirty = 1;
        tps_now = t; tps_count = 0; tps_t0 = now;
    }
    int in_game = in_game_screen();
    if (in_game && U.running && !U.t_on) {
        uint32_t iv = speed_ms();
        if ((int32_t)(now - U.next_tick) >= 0) {
            /* MAX runs a few hours per frame; fast speeds catch up on hours they owe */
            int n = iv ? 1 + (int)((now - U.next_tick) / iv) : 4;
            if (n > 4) n = 4;
            for (int i = 0; i < n && U.running; i++) {
                int day = G.day;
                sim_tick();
                tps_count++;
                handle_events();
                int every = AUTOSAVE_DAYS[CFG.autosave];
                if (every && G.day != day && G.day % every == 0 && G.day != U.last_day_autosave) {
                    U.last_day_autosave = G.day;
                    if (plat_fs_ready()) ui_msg(C_DIM, ui_save(0) ? "Autosaved" : "Autosave failed");
                }
            }
            U.next_tick = (iv && (int32_t)(now - U.next_tick) < (int32_t)iv) ? U.next_tick + iv : now + iv;
            U.dirty = 1;
        }
    }
    if (in_game && G.scn.kind && G.scn.state != SS_RUNNING && !G.scn.seen) {   /* the goal was decided */
        G.scn.seen = 1; U.running = 0; U.screen = SCR_GOAL; U.t_on = U.cmd_on = 0; U.dirty = 1;
    }
    if (U.msg[0] && now > U.msg_until && !msg_sticky()) { U.msg[0] = 0; U.dirty = 1; }
    if (U.dirty) { U.dirty = 0; draw(); }
    else if (!got) plat_idle();
}

/* ---------- touch ----------
 * A tap is a mouse click, moved to the nearest button first because a finger
 * covers several text cells. Drags pan lists. The platform also shows real
 * buttons for the keys on the hint lines, which it asks for here. */
int ui_pan;
void ui_touch_pan(int rows) {
    if (!rows || U.t_on || U.cmd_on || U.op_entry) return;
    mclick.on = 0;
    int k = rows < 0 ? K_UP : K_DOWN, n = abs(rows);
    if (U.screen == SCR_MARKET || U.screen == SCR_BROKERS || U.screen == SCR_PORT) {
        ui_pan = rows; draw();
        if (!ui_pan) return;            /* the list took it */
        ui_pan = 0;
        if (U.screen != SCR_PORT) return;
    }
    if (U.screen == SCR_HEAT || U.screen == SCR_CHART || U.screen == SCR_ASSET) return;
    if (U.screen == SCR_NEWGAME || U.screen == SCR_MENU) return;
    for (int i = 0; i < n && i < 40; i++) feed_key(k);
    U.dirty = 1;
}
static int box_dist(int x, int y, int x0, int y0, int x1, int y1) {   /* squared; 0 inside */
    int dx = x < x0 ? x0 - x : x >= x1 ? x - x1 + 1 : 0, dy = y < y0 ? y0 - y : y >= y1 ? y - y1 + 1 : 0;
    return dx * dx + dy * dy;
}
int ui_touch_snap(int *x, int *y, int r) {
    int best = r * r + 1, bx = *x, by = *y;
#define TRY(X0, Y0, X1, Y1) do { int d_ = box_dist(*x, *y, X0, Y0, X1, Y1); \
        if (d_ < best) { best = d_; bx = ((X0) + (X1)) / 2; by = ((Y0) + (Y1)) / 2; } } while (0)
    for (int i = 0; i < nkcap; i++) TRY(kcap[i].x0, kcap[i].y, kcap[i].x1, kcap[i].y + CH);
    for (int i = 0; i < nhits; i++) TRY(hits[i].x0, hits[i].y, hits[i].x1, hits[i].y + CH);
    if (has_header()) for (int i = 0; i < tab_n; i++) TRY(tab_hit[i].c0 * CW, ROWY(1), tab_hit[i].c1 * CW, ROWY(1) + CH);
#undef TRY
    if (best == 0 || best > r * r) return 0;       /* already on one, or none near */
    if (U.screen == SCR_HEAT && *y > ROWY(4) && *y < ROWY(R_END) - CH) return 0;   /* tiles are targets themselves */
    if (chart_mouse_in(*x, *y)) return 0;
    *x = bx; *y = by;
    return 1;
}
int ui_touch_chart(int x, int y) { return U.screen == SCR_CHART && !U.t_on && !U.cmd_on && chart_mouse_in(x, y); }
int ui_touch_busy(void) { return mclick.on; }
void ui_touch_global(int k) {
    if (!in_game_screen() && U.screen != SCR_ADMIN) return;
    if (k == 'm' || k == K_F12 || k == K_F1) { U.t_on = U.cmd_on = 0; U.op_entry = 0; }
    global_key(k); handle_events(); U.dirty = 1;
}
void ui_touch_tab(int key) {
    if (!in_game_screen() && U.screen != SCR_ADMIN) return;
    U.t_on = U.cmd_on = 0; U.op_entry = U.op_typed = 0; mclick.on = 0;
    for (int h = 0; h < NHUBS; h++) if (HUBS[h].key == key) hub_key(h);
    U.dirty = 1;
}
int ui_touch_hub(void) {
    int h = hub_of(NULL);
    return h >= 0 ? HUBS[h].key : in_game_screen() || U.screen == SCR_ADMIN ? '?' : 0;
}
int ui_touch_typing(void) {
    return U.cmd_on || (U.screen == SCR_EDIT && scen_typing());
}
/* "Ent:open B/S/H/C T:filter" -> 10 open, 98 Buy, 115 Sell ... Keys that have
 * their own fixed button (arrows, Enter without a label, Esc, Space) are left out. */
void ui_touch_buttons(char *out, int len) {
    int n = 0, last = -1;                    /* last: where the label being built ends */
    int seen[40], ns = 0;
    out[0] = 0;
    const char *s = hint_line;
    if (U.cmd_on) return;
    while (*s) {
        if (*s == ' ' || *s == '\n') { if (*s == '\n') last = -1; s++; continue; }
        int w = 0; while (s[w] && s[w] != ' ' && s[w] != '\n') w++;
        int k = 0; while (k < w && s[k] != ':') k++;
        int keyw = k < w ? k : is_key_word(s, w) ? w : 0;
        const char *lab = s + k + 1; int ll = k < w ? w - k - 1 : 0;
        if (!keyw) {                          /* a word of the label before it */
            if (last >= 0 && n + w + 2 < len && !(w == 1 && s[0] == '/')) { memcpy(out + n, " ", 1); memcpy(out + n + 1, s, (size_t)w); n += w + 1; out[n] = 0; }
            s += w; continue;
        }
        last = -1;
        for (int i = 0; i < keyw; ) {
            int j = i; while (j < keyw && !(s[j] == '/' && j > i)) j++;
            int code = key_named(s + i, j - i), multi = i > 0 || j < keyw, l1 = ll;
            const char *lb = lab;
            char nm[2] = { s[i], 0 };
            i = j + 1;
            if (code == K_UP || code == K_DOWN || code == K_LEFT || code == K_RIGHT || code == K_ESC || code == ' ' || !code) continue;
            if (code == K_ENTER && (!ll || (ll == 4 && !strncmp(lab, "done", 4)))) continue;
            int dup = 0; for (int q = 0; q < ns; q++) dup |= seen[q] == code;
            if (dup || ns == 40) continue;
            seen[ns++] = code;
            if (!ll || multi || code == ']') {
                const char *t = code == 'b' ? "Buy" : code == 's' ? "Sell" : code == 'h' ? "Short" : code == 'c' ? "Cover"
                              : code == 'v' ? "View" : code == 'w' ? "Watch" : code == 'x' ? "Close"
                              : code == '[' ? "[ Prev" : code == ']' ? "] Next" : code == K_PGUP ? "Page up" : code == K_PGDN ? "Page down"
                              : code == K_F4 ? "Futures off" : nm;
                if (code == K_F4) continue;
                /* "[ ]:range" is a pair: both get the name, with an arrow each way */
                static char pair[2][28];
                const char *pl = code == ']' ? (ll ? lab : NULL) : code == '[' && !strncmp(s + w, " ]:", 3) ? s + w + 3 : NULL;
                if (pl) {
                    int pn = (int)strcspn(pl, " \n"), hi = code == ']';
                    snprintf(pair[hi], sizeof pair[hi], hi ? "%.*s >" : "< %.*s", pn > 20 ? 20 : pn, pl);
                    t = pair[hi];
                }
                l1 = (int)strlen(t);
                lb = t;
            }
            if (n + l1 + 12 >= len) return;
            n += snprintf(out + n, (size_t)(len - n), "%s%d\t%.*s", n ? "\n" : "", code, l1, lb);
            last = !ll || multi || code == ']' ? -1 : n;
        }
        s += w;
    }
}
