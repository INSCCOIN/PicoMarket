/* UI core: frame loop, real-time clock, header, shared drawing helpers. */
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "ui.h"

UI U;

static const uint32_t SPEED_MS[] = { 2000, 1000, 500, 250, 100, 0 };
static const char *SPEED_TXT[] = { "x1", "x2", "x4", "x8", "x20", "MAX" };
#define NSPEED 6

void ui_msg(int col, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vsnprintf(U.msg, sizeof U.msg, fmt, ap);
    va_end(ap);
    U.msg_col = col;
    U.msg_until = plat_ms() + 6000;
    U.dirty = 1;
}

int pct_color(float v) { return v > 0.00005f ? C_UP : (v < -0.00005f ? C_DN : C_DIM); }

void fmt_pct(char *b, float v) {
    float p = v * 100;
    if (!isfinite(p)) p = 0;
    p = clampf(p, -99999, 99999);
    if (fabsf(p) >= 1000) sprintf(b, "%+.0f%%", p);
    else if (fabsf(p) >= 100) sprintf(b, "%+.0f%%", p);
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
            int k = G.hist_n < 20 ? G.hist_n : 20;
            float c = a->h_close[(G.hist_pos - k + HIST * 2) % HIST];
            return c > 0 ? a->price / c - 1 : 0;
        }
        case SORT_VOL: return a->vol_today * a->price;
        case SORT_CAP: return a->price * (a->crypto ? a->supply : a->shares);
    }
    return -(float)i;
}

int visible_assets(int *out) {
    int n = 0;
    if (U.filter == F_WATCH) {
        for (int k = 0; k < G.nwatch; k++) out[n++] = G.watch[k];
    } else {
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (U.filter == F_STOCKS && a->crypto) continue;
            if (U.filter == F_CRYPTO && !a->crypto) continue;
            out[n++] = i;
        }
    }
    if (U.sort != SORT_LIST) {
        for (int i = 1; i < n; i++) {
            int v = out[i]; float kv = sort_key(v); int j = i - 1;
            while (j >= 0 && sort_key(out[j]) < kv) { out[j + 1] = out[j]; j--; }
            out[j + 1] = v;
        }
    }
    return n;
}

/* ---------- charts ---------- */
static void bar_at(int ai, int k, int n, float *o, float *h, float *l, float *c) {
    /* k = 0..n-1, last bar is today's live bar */
    const Asset *a = &G.a[ai];
    if (k == n - 1) { *o = a->open; *h = a->hi; *l = a->lo; *c = a->price; return; }
    int back = n - 1 - k;
    int idx = (G.hist_pos - back + HIST * 4) % HIST;
    *o = a->h_open[idx]; *h = a->h_hi[idx]; *l = a->h_lo[idx]; *c = a->h_close[idx];
}

void draw_chart(int x, int y, int w, int h, int ai, int days, int candles) {
    gfx_fill(x, y, w, h, C_PANEL);
    int n = days + 1;
    if (n > G.hist_n + 1) n = G.hist_n + 1;
    if (n < 2) return;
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
    gfx_text_px(x + 2, y + 1, b1, C_DIM, -1);
    gfx_text_px(x + 2, y + h - CH, b2, C_DIM, -1);
#undef YOF
}

/* line chart of a ring buffer aligned with the global history */
void draw_series(int x, int y, int w, int h, const float *ring, const double *dring, int n, int color) {
    gfx_fill(x, y, w, h, C_PANEL);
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
void draw_header(void) {
    gfx_rows(0, 1, C_BAR);
    char d[32]; fmt_date(d, G.day, G.hour);
    gfx_text(0, 0, "PicoMarket", C_HI, C_BAR);
    gfx_text(11, 0, d, C_FG, C_BAR);
    const char *sp = U.running ? SPEED_TXT[U.speed] : "PAUSE";
    gfx_text(32, 0, sp, U.running ? C_UP : C_ORANGE, C_BAR);
    double eq = equity_of(0);
    char e[20]; fmt_money(e, eq);
    float r = (float)(eq / G.start_cash - 1);
    int bat = plat_battery();
    int ecol = 38;
    gfx_text(ecol, 0, e, C_FG, C_BAR);
    if (bat >= 0) gfx_textf(49, 0, bat < 20 ? C_DN : C_DIM, C_BAR, "%3d%%", bat > 100 ? 100 : bat);
    else { char p[12]; fmt_pct(p, r); gfx_text(53 - (int)strlen(p), 0, p, pct_color(r), C_BAR); }

    static const char *tabs[NUM_SCR] = { "Mkt", "Ast", "Port", "News", "Log", "Ord", "Brk", "Eco", "Save", "Help" };
    gfx_rows(1, 1, C_PANEL);
    int c = 0;
    for (int i = 0; i < NUM_SCR; i++) {
        int on = U.screen == i;
        char t[10]; snprintf(t, sizeof t, "%d%s", (i + 1) % 10, tabs[i]);
        gfx_text(c, 1, t, on ? C_BG : C_DIM, on ? C_HI : C_PANEL);
        c += (int)strlen(t) + 1;
    }
}

static void draw_footer(void) {
    gfx_rows(24, 2, C_BG);
    if (U.msg[0] && (plat_ms() < U.msg_until || !U.running)) {
        gfx_rows(24, 1, U.msg_col == C_ORANGE ? C_DNBG : C_PANEL);
        gfx_text(0, 24, U.msg, U.msg_col, -1);
    } else {
        /* scrolling-free ticker: newest headline */
        if (G.news_n) {
            const News *n = &G.news[(G.news_head - 1 + MAX_NEWS) % MAX_NEWS];
            gfx_text(0, 24, n->text, n->tone > 0 ? C_UP : n->tone < 0 ? C_DN : C_DIM, -1);
        }
    }
    if (U.cmd_on) { cmd_draw(); return; }
    static const char *hints[NUM_SCR] = {
        "Ent:open B/S/H/C:trade T:filter O:sort W:watch",
        "</>:asset [ ]:range V:candles B/S/H/C A:alert",
        "Up/Dn Ent:open X:close position",
        "Up/Dn:scroll F:this asset only",
        "Up/Dn:scroll T:your trades / market tape",
        "Up/Dn X:cancel E:amend Z:cancel all",
        "Up/Dn: broker holdings",
        "Economy, rates, sectors and crypto cycle",
        "Up/Dn Ent:load S:save here N:new game",
        "</>:page",
    };
    gfx_text(0, 25, U.screen < NUM_SCR ? hints[U.screen] : "", C_DIM, -1);
    gfx_text(47, 25, "Spc +-", C_DIM, -1);
}

/* ---------- main loop ---------- */
void ui_init(void) {
    memset(&U, 0, sizeof U);
    U.screen = SCR_MENU;
    U.speed = 1;
    U.range = 1;
    U.candles = 1;
    U.ng.cash = 100000; U.ng_cash_i = 2;
    U.ng.nstocks = 24; U.ng.ncoins = 10; U.ng.nbrokers = 24;
    U.dirty = 1;
    U.last_day_autosave = -1;
    int32_t d; double e; uint32_t s;
    U.menu_sel = slot_info(0, &d, &e, &s) ? 0 : 1;
}

static void draw(void) {
    gfx_clear(C_BG);
    if (U.screen == SCR_MENU) { scr_menu(); gfx_flush(0); return; }
    if (U.screen == SCR_NEWGAME) { scr_newgame(); gfx_flush(0); return; }
    draw_header();
    switch (U.screen) {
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
    }
    draw_footer();
    if (U.t_on) ticket_draw();
    gfx_flush(0);
}

/* flash writes stall for a moment on the PicoCalc: say so first */
int ui_save(int slot) {
    ui_msg(C_HI, "Saving to slot %d...", slot);
    draw();
    int ok = save_game(slot) > 0;
    U.msg[0] = 0;
    return ok;
}

static int global_key(int k) {
    if (k == ' ') {
        U.running = !U.running;
        U.next_tick = plat_ms() + SPEED_MS[U.speed];
        return 1;
    }
    if (k == '+' || k == '=') { if (U.speed < NSPEED - 1) U.speed++; U.running = 1; return 1; }
    if (k == '-' || k == '_') { if (U.speed > 0) U.speed--; return 1; }
    if (k == '.' && !U.running) { sim_tick(); return 1; }
    if (k == ':' || k == '/' || k == K_TAB) { U.cmd_on = 1; U.cmd_len = 0; U.cmd[0] = 0; return 1; }
    if (k == K_F5) {
        int ok = ui_save(1);
        ui_msg(ok ? C_UP : C_DN, ok ? "Quick-saved to slot 1" : "Save failed");
        return 1;
    }
    if (k == K_F1) { U.screen = SCR_HELP; return 1; }
    if (k >= '0' && k <= '9') { U.screen = k == '0' ? SCR_HELP : k - '1'; return 1; }
    if (k == K_ESC) { U.screen = SCR_MARKET; return 1; }
    if (k == 'm' || k == 'M') { U.running = 0; U.screen = SCR_MENU; return 1; }
    return 0;
}

static void handle_events(void) {
    if (EV.msg[0]) {
        ui_msg((EV.flags & EV_PAUSE) ? C_ORANGE : C_HI, "%s", EV.msg);
        EV.msg[0] = 0;
    }
    if (EV.flags & EV_PAUSE) {
        U.running = 0;
        EV.flags = 0;
    }
}

void ui_frame(void) {
    int k;
    int got = 0;
    while ((k = plat_key()) >= 0) {
        got = 1;
        U.dirty = 1;
        if (U.screen == SCR_MENU) { key_menu(k); continue; }
        if (U.screen == SCR_NEWGAME) { key_newgame(k); continue; }
        if (U.t_on) { ticket_key(k); handle_events(); continue; }
        if (U.cmd_on) { cmd_key(k); handle_events(); continue; }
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
        }
        if (!used) global_key(k);
        handle_events();
    }
    uint32_t now = plat_ms();
    if (U.screen < NUM_SCR && U.running && !U.t_on) {
        uint32_t iv = SPEED_MS[U.speed];
        if ((int32_t)(now - U.next_tick) >= 0) {
            int n = iv ? 1 : 4;          /* MAX runs a few hours per frame */
            for (int i = 0; i < n && U.running; i++) {
                int day = G.day;
                sim_tick();
                handle_events();
                if (G.day != day && G.day % 20 == 0 && G.day != U.last_day_autosave) {
                    U.last_day_autosave = G.day;
                    ui_save(0);
                    ui_msg(C_DIM, "Autosaved");
                }
            }
            U.next_tick = (iv && (int32_t)(now - U.next_tick) < (int32_t)iv) ? U.next_tick + iv : now + iv;
            U.dirty = 1;
        }
    }
    if (U.msg[0] && now > U.msg_until && U.running) { U.msg[0] = 0; U.dirty = 1; }
    if (U.dirty) { U.dirty = 0; draw(); }
    else if (!got) plat_idle();
}
