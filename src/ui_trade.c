/* Order ticket and the command line. */
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include "ui.h"

enum { TF_SIDE, TF_TYPE, TF_QTY, TF_PRICE, TF_TIF, TF_SL, TF_TP, TF_SEND, NTF };

/* a suggested size: whole shares once there is at least one (you can still type 2.5) */
static float nice_qty(const Asset *a, float q) {
    if (!a->crypto && q >= 1) return floorf(q);
    return lot_round(a, q);
}
static const char *SIDE_NAME[] = { "BUY", "SELL", "SHORT", "COVER" };
static const char *TYPE_NAME[] = { "Market", "Limit", "Stop", "Trailing stop", "TWAP" };
static const float PRESETS[] = { 0.10f, 0.25f, 0.50f, 0.75f, 1.0f };
static int t_preset = -1;

static int is_entry(int side) { return side == SIDE_BUY || side == SIDE_SHORT; }
static int is_buy(int side) { return side == SIDE_BUY || side == SIDE_COVER; }

static int field_visible(int f) {
    int ty = U.t.type;
    if (f == TF_PRICE) return ty != OT_MARKET;
    if (f == TF_TIF) return ty == OT_LIMIT;
    if (f == TF_SL || f == TF_TP) return is_entry(U.t.side) && CFG.f_advorders;
    return 1;
}

static float max_qty(void) {
    return max_affordable(0, U.t.asset, U.t.side);
}

static void default_price(void) {
    const Asset *a = &G.a[U.t.asset];
    int b = is_buy(U.t.side);
    if (U.t.type == OT_LIMIT) U.t.price = tick_round(a, b ? bid_of(a) : ask_of(a));
    if (U.t.type == OT_STOP) U.t.stop = tick_round(a, a->price * (b ? 1.05f : 0.95f));
}

void ticket_open(int ai, int side) {
    const Asset *a = &G.a[ai];
    memset(&U.t, 0, sizeof U.t);
    U.t.asset = ai; U.t.side = side; U.t.type = OT_MARKET; U.t.owner = 0;
    U.t_trail_pct = 8; U.t_slices = 7;
    U.t_on = 1; U.t_field = TF_QTY; U.t_edit = 0; U.t_amend = 0;
    float p = G.ppos[ai];
    if (side == SIDE_SELL && p > 0) { U.t.qty = p; t_preset = 4; }
    else if (side == SIDE_COVER && p < 0) { U.t.qty = -p; t_preset = 4; }
    else {
        /* about 10% of equity by default */
        float q = (float)(equity_of(0) * 0.10 / a->price);
        float mx = max_qty();
        if (q > mx) q = mx;
        U.t.qty = nice_qty(a, q);
        t_preset = -1;
    }
    if (a->halted) ui_msg(C_ORANGE, "%s is halted: orders will be rejected", a->tk);
}

void ticket_amend(Order *o) {
    U.t = *o;
    U.t_on = 1; U.t_field = TF_QTY; U.t_edit = 0;
    U.t_amend = o->id;
    U.t_trail_pct = o->trail > 0 ? o->trail * 100 : 8;
    U.t_slices = o->twap_n ? o->twap_left : 7;
}

static void move_field(int d) {
    for (int i = 0; i < NTF; i++) {
        U.t_field = (U.t_field + d + NTF) % NTF;
        if (field_visible(U.t_field)) return;
    }
}

static float *price_field(void) {
    if (U.t.type == OT_LIMIT) return &U.t.price;
    if (U.t.type == OT_STOP) return &U.t.stop;
    return NULL;
}

static void commit_edit(void) {
    if (!U.t_edit) return;
    U.t_edit = 0;
    double dv; float v = money_arg(U.t_buf, &dv) ? (float)dv : (float)atof(U.t_buf);
    const Asset *a = &G.a[U.t.asset];
    switch (U.t_field) {
        case TF_QTY: (void)a; U.t.qty = qty_round(0, U.t.asset, U.t.side, v); t_preset = -1; break;
        case TF_PRICE:
            if (U.t.type == OT_TRAIL) U.t_trail_pct = clampf(v, 0.1f, 50);
            else if (U.t.type == OT_TWAP) U.t_slices = (int)clampf(v, 2, 35);
            else if (price_field()) *price_field() = tick_round(a, v);
            break;
        case TF_SL: U.t.sl = v > 0 ? tick_round(a, v) : 0; break;
        case TF_TP: U.t.tp = v > 0 ? tick_round(a, v) : 0; break;
    }
}

static void submit(void) {
    commit_edit();
    Order o = U.t;
    o.owner = 0;
    o.trail = U.t_trail_pct / 100.0f;
    o.twap_n = (uint8_t)U.t_slices;
    o.oco = 0;
    if (o.type != OT_LIMIT) o.price = 0;
    if (o.type == OT_MARKET || o.type == OT_TWAP) o.gtc = 0;
    if (!is_entry(o.side)) { o.sl = o.tp = 0; }
    if (U.t_amend) cancel_order(U.t_amend);
    char res[64];
    uint32_t id = place_order(&o, res, sizeof res);
    if (!id) { ui_msg(C_DN, "%s", res); if (!U.t_amend) return; }
    else ui_msg(C_UP, "%s", res);
    U.t_on = 0;
}

int ticket_key(int k) {
    const Asset *a = &G.a[U.t.asset];
    if (k == K_ESC) { U.t_on = 0; return 1; }
    if (k == K_ENTER) {
        if (U.t_edit) { commit_edit(); return 1; }
        submit(); return 1;
    }
    if ((k >= '0' && k <= '9') || k == '.') {
        if (U.t_field == TF_QTY || U.t_field == TF_PRICE || U.t_field == TF_SL || U.t_field == TF_TP) {
            if (!U.t_edit) { U.t_edit = 1; U.t_buf[0] = 0; }
            int n = (int)strlen(U.t_buf);
            if (n < 14) { U.t_buf[n] = (char)k; U.t_buf[n + 1] = 0; }
        }
        return 1;
    }
    /* short numbers while typing a quantity: 2.5k, 1m, 3b */
    if (U.t_edit && U.t_field == TF_QTY && k < 128 && k > 0 && strchr("kmbtqaisxKMBTQAISX", k)) {
        int n = (int)strlen(U.t_buf);
        if (n && n < 14) { U.t_buf[n] = (char)k; U.t_buf[n + 1] = 0; }
        return 1;
    }
    if (k == K_BS) {
        if (U.t_edit) { int n = (int)strlen(U.t_buf); if (n) U.t_buf[n - 1] = 0; }
        else if (U.t_field == TF_SL) U.t.sl = 0;
        else if (U.t_field == TF_TP) U.t.tp = 0;
        return 1;
    }
    if (k == K_DEL) { if (U.t_field == TF_SL) U.t.sl = 0; if (U.t_field == TF_TP) U.t.tp = 0; return 1; }
    if (k == K_UP) { commit_edit(); move_field(-1); return 1; }
    if (k == K_DOWN || k == K_TAB) { commit_edit(); move_field(1); return 1; }
    if ((k == '+' || k == '-' || k == '=') && U.t_field == TF_QTY) {   /* finer than the presets: 1, 2, 5, 10, 20 ... */
        commit_edit();
        float q = (float)ladder(U.t.qty, k == '-' ? -1 : 1), mx = max_qty();
        if (q > mx && mx > 0) q = mx;
        q = nice_qty(a, q);
        if (q > 0) U.t.qty = q;
        t_preset = -1;
        return 1;
    }
    int d = k == K_RIGHT ? 1 : k == K_LEFT ? -1 : 0;
    if (!d) return 1;
    commit_edit();
    switch (U.t_field) {
        case TF_SIDE:
            do U.t.side = (U.t.side + d + 4) % 4; while (U.t.side == SIDE_SHORT && !CFG.f_short);
            default_price(); break;
        case TF_TYPE: {
            int nt = CFG.f_advorders ? NUM_OT : 2;     /* market and limit only */
            U.t.type = (U.t.type + d + nt) % nt; default_price(); break;
        }
        case TF_QTY: {
            t_preset = t_preset < 0 ? (d > 0 ? 0 : 4) : (t_preset + d + 5) % 5;
            U.t.qty = t_preset == 4 ? max_qty() : nice_qty(a, max_qty() * PRESETS[t_preset]);
            break;
        }
        case TF_PRICE:
            if (U.t.type == OT_TRAIL) U.t_trail_pct = clampf(U.t_trail_pct + d * 0.5f, 0.5f, 50);
            else if (U.t.type == OT_TWAP) U.t_slices = (int)clampf((float)(U.t_slices + d), 2, 35);
            else if (price_field()) {
                float *p = price_field();
                float nv = tick_round(a, *p * (1 + d * 0.0025f));
                if (nv == *p) nv = tick_round(a, *p + d * (a->crypto ? *p * 0.0001f : (*p >= 1 ? 0.01f : 0.0001f)));
                *p = nv;
            }
            break;
        case TF_TIF: U.t.gtc = !U.t.gtc; break;
        case TF_SL: {
            float ref = U.t.type == OT_LIMIT ? U.t.price : a->price;
            int b = U.t.side == SIDE_BUY;
            if (U.t.sl <= 0) U.t.sl = tick_round(a, ref * (b ? 0.95f : 1.05f));
            else U.t.sl = tick_round(a, U.t.sl * (1 + d * 0.005f));
            break;
        }
        case TF_TP: {
            float ref = U.t.type == OT_LIMIT ? U.t.price : a->price;
            int b = U.t.side == SIDE_BUY;
            if (U.t.tp <= 0) U.t.tp = tick_round(a, ref * (b ? 1.10f : 0.90f));
            else U.t.tp = tick_round(a, U.t.tp * (1 + d * 0.005f));
            break;
        }
    }
    return 1;
}

/* clicks on the ticket: a row picks it, < > change it, - + step the quantity */
static void t_pick(int f) { commit_edit(); U.t_field = f; }
static void t_arrow(int id) { t_pick(id >> 2); ticket_key((id & 3) == 0 ? K_LEFT : (id & 3) == 1 ? K_RIGHT : (id & 3) == 2 ? '-' : '+'); }
static void t_send(int id) { (void)id; commit_edit(); U.t_field = TF_SEND; submit(); }

/* The ticket is the right half of the screen; the left half keeps the market in
 * view: price, a 20-day chart and the order book you are about to trade into. */
static void ticket_draw_320(void);
/* the ticket: on the PicoCalc it fills the screen; on a wide grid it is a
 * dialog in the middle, over a dimmed screen */
void ticket_draw(void) {
    if (!WIDE) { ticket_draw_320(); return; }
    int vw = SCR_W - 8 * CW; if (vw > 108 * CW) vw = 108 * CW; vw &= ~1;
    int x = ((SCR_W - vw) / 2) & ~1, y = (ROWY(R_STAT) - ROWY(2) - 22 * CH) / 2 - 2;
    if (y < 0) y = 0;
    gfx_shadow(0, ROWY(2), SCR_W, ROWY(R_STAT) - ROWY(2));
    gfx_fill(x - 3, y + ROWY(2) - 3, vw + 6, 23 * CH + 6, C_BG);
    gfx_box(x - 3, y + ROWY(2) - 3, vw + 6, 23 * CH + 6, C_DARK);
    gfx_view(x, y, vw, 320);
    ticket_draw_320();
    gfx_view_end();
}
static void ticket_draw_320(void) {
    const Asset *a = &G.a[U.t.asset];
    /* an upright phone gets a row of space around every field, for fingers */
    const int st = TALL ? 2 : 1, end = TALL ? 36 : 24;
    const int L = 0, LW = TALL ? 26 : COLS > 53 ? COLS - 40 : 26, c0 = LW + 1, w = COLS - c0;   /* left pane, ticket pane */
    int col = is_buy(U.t.side) ? C_UP : C_DN;
    char b1[24], b2[24], b3[24];
    gfx_fill(0, ROWY(2), SCR_W, ROWY(end) - ROWY(2), C_BG);

    /* ---- left: the market ---- */
    float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
    fmt_price(b1, a->price); fmt_pct(b2, dc);
    gfx_text(L, 2, a->tk, asset_color(a), -1);
    gfx_text(L + 6, 2, b1, C_FG, -1);
    gfx_text(L + 7 + (int)strlen(b1), 2, b2, pct_color(dc), -1);
    draw_chart(L * CW, ROWY(3), LW * CW - 4, 7 * CH, U.t.asset, LW > 40 ? 60 : 20, 1);
    gfx_rows(11, 1, C_PANEL);
    gfx_fill(LW * CW - 2, ROWY(11), SCR_W, CH, C_BG);
    gfx_text(L, 11, " ORDER BOOK", C_DIM, C_PANEL);
    book_side(L + 2, 11, U.t.asset, 1);
    book_side(L + 2, 11, U.t.asset, 0);
    gfx_fill((L + 3) * CW, ROWY(16), 20 * CW, 1, C_DARK);
    float pos = G.ppos[U.t.asset];
    if (pos) {
        fmt_qty(b1, a, pos); fmt_price(b2, G.pavg[U.t.asset]);
        gfx_textf(L, 21, C_DIM, -1, "Hold %s", b1);
        gfx_textf(L, 22, C_DIM, -1, "avg %s", b2);
    } else gfx_text(L, 21, "No position", C_DARK, -1);

    /* ---- right: the ticket ---- */
    int px = c0 * CW - 4;
    gfx_fill(px, ROWY(2), SCR_W - px, ROWY(end) - ROWY(2), C_PANEL);
    gfx_fill(px, ROWY(2), 2, ROWY(end) - ROWY(2), col);
    gfx_fill(px + 2, ROWY(2), SCR_W - px - 2, CH + 2, col == C_UP ? C_UPBG : C_DNBG);
    gfx_round(c0 * CW, ROWY(2), (int)strlen(SIDE_NAME[U.t.side]) * CW + 3, CH - 1, col);
    gfx_text_px(c0 * CW + 2, ROWY(2), SIDE_NAME[U.t.side], C_BG, -1);
    gfx_textf(c0 + (int)strlen(SIDE_NAME[U.t.side]) + 1, 2, C_FG, -1, "%s%s", U.t_amend ? "amend " : "", a->tk);
    fmt_price(b1, bid_of(a)); fmt_price(b2, ask_of(a));
    gfx_textf(c0, 3, C_DIM, -1, "bid");
    gfx_text(c0 + 4, 3, b1, C_UP, -1);
    gfx_textf(c0 + 13, 3, C_DIM, -1, "ask");
    gfx_text(c0 + 17, 3, b2, C_DN, -1);

    int row = 5;
    for (int f = 0; f < NTF; f++) {
        if (!field_visible(f)) continue;
        int sel = U.t_field == f;
        if (sel && f != TF_SEND) { gfx_fill(c0 * CW - 2, ROWY(row), w * CW + 2, CH, C_SEL); gfx_fill(c0 * CW - 2, ROWY(row), 2, CH, C_HI); }
        int bg = sel ? C_SEL : -1;
        const char *label = "";
        char val[48] = "";
        switch (f) {
            case TF_SIDE: label = "Side"; snprintf(val, sizeof val, "%s", SIDE_NAME[U.t.side]); break;
            case TF_TYPE: label = "Type"; snprintf(val, sizeof val, "%s", TYPE_NAME[U.t.type]); break;
            case TF_QTY:
                label = "Qty";
                fmt_qty(b1, a, U.t.qty);
                if (t_preset >= 0) snprintf(val, sizeof val, "%s %d%%", b1, (int)(PRESETS[t_preset] * 100));
                else snprintf(val, sizeof val, "%s", b1);
                break;
            case TF_PRICE:
                if (U.t.type == OT_TRAIL) { label = "Trail"; snprintf(val, sizeof val, "%.1f%%", U.t_trail_pct); }
                else if (U.t.type == OT_TWAP) { label = "Slices"; snprintf(val, sizeof val, "%d hours", U.t_slices); }
                else { label = U.t.type == OT_LIMIT ? "Limit" : "Trigger"; fmt_price(val, *price_field()); }
                break;
            case TF_TIF: label = "Expires"; snprintf(val, sizeof val, "%s", U.t.gtc ? "GTC" : "Day"); break;
            case TF_SL: label = "Stop-loss"; if (U.t.sl > 0) fmt_price(val, U.t.sl); else strcpy(val, "off"); break;
            case TF_TP: label = "Take-prof"; if (U.t.tp > 0) fmt_price(val, U.t.tp); else strcpy(val, "off"); break;
            case TF_SEND: break;
        }
        val[13] = 0;
        if (f == TF_SEND) ui_hit(c0 + 5, row, 15, 0, t_send);
        else {
            ui_hit(c0, row, 10, f, t_pick);
            ui_hit(c0 + 10, row, 1, f * 4, t_arrow);
            ui_hit(COLS - 1, row, 1, f * 4 + 1, t_arrow);
            if (f == TF_QTY && !(sel && U.t_edit)) {
                ui_hit(c0 + 11, row, COLS - 2 - c0 - 11 - 6, f, t_pick);
                gfx_round((COLS - 6) * CW, ROWY(row) + 1, CW + 1, CH - 2, C_DARK); gfx_char_px((COLS - 6) * CW + 1, ROWY(row), '-', C_FG, -1);
                gfx_round((COLS - 3) * CW, ROWY(row) + 1, CW + 1, CH - 2, C_DARK); gfx_char_px((COLS - 3) * CW + 1, ROWY(row), '+', C_FG, -1);
                ui_hit(COLS - 6, row, 1, f * 4 + 2, t_arrow); ui_hit(COLS - 3, row, 1, f * 4 + 3, t_arrow);
            } else ui_hit(c0 + 11, row, COLS - 1 - c0 - 11, f, t_pick);
        }
        if (f == TF_SEND) {
            int bx = (c0 + 5) * CW - 2, by = ROWY(row) + 1, bw = 14 * CW + 4;
            if (sel) { gfx_round(bx, by, bw, CH + 1, col); gfx_text_px(bx + 3 + CW, by, "SEND ORDER", C_BG, -1); }
            else { gfx_round(bx, by, bw, CH + 1, col); gfx_round(bx + 1, by + 1, bw - 2, CH - 1, C_PANEL); gfx_text_px(bx + 3 + CW, by, "SEND ORDER", col, -1); }
        } else {
            gfx_text(c0, row, label, sel ? C_FG : C_DIM, bg);
            if (sel && U.t_edit) gfx_textf(c0 + 10, row, C_HI, bg, "%s_", U.t_buf);
            else {
                gfx_text(c0 + 10, row, "<", sel ? C_HI : C_DARK, bg);
                gfx_text(c0 + 11, row, val, C_FG, bg);
                gfx_text(COLS - 1, row, ">", sel ? C_HI : C_DARK, bg);
            }
        }
        row += st;
    }
    /* what the order does to you, before you send it */
    row += TALL ? 1 : 2;
    gfx_fill(c0 * CW, ROWY(row) - 3, w * CW - 4, 1, C_DARK);
    float q = U.t.qty;
    float avg = 0, touch = is_buy(U.t.side) ? ask_of(a) : bid_of(a);
    if (U.t.type == OT_MARKET || U.t.type == OT_TWAP) {
        float fq = estimate_fill(U.t.asset, U.t.side, U.t.type == OT_TWAP ? q / (U.t_slices ? U.t_slices : 1) : q, &avg);
        float slip = touch > 0 ? fabsf(avg / touch - 1) : 0;
        fmt_price(b1, avg);
        gfx_textf(c0, row++, C_FG, -1, "Avg %s", b1);
        gfx_textf(c0, row++, slip > 0.01f ? C_ORANGE : C_DIM, -1, "Slippage %.2f%%", slip * 100);
        if (U.t.type == OT_MARKET && fq < q * 0.999f) { fmt_qty(b2, a, fq); gfx_textf(c0, row++, C_ORANGE, -1, "Book fills ~%s", b2); }
    } else if (U.t.type == OT_LIMIT) { avg = U.t.price; gfx_text(c0, row++, "Rests until it trades", C_DIM, -1); }
    else { avg = U.t.type == OT_STOP ? U.t.stop : a->price; gfx_text(c0, row++, "Market when triggered", C_DIM, -1); }
    double notional = (double)q * (avg > 0 ? avg : a->price);
    double fee = player_fee(a, notional);
    fmt_money(b1, notional); fmt_money(b2, fee);
    gfx_textf(c0, row++, C_FG, -1, "Value %s", b1);
    gfx_textf(c0, row++, C_DIM, -1, "Fee %s", b2);
    /* cash after: buys spend it, sells bring it in, shorts lock 150% */
    double fc = free_cash(0);
    double after = U.t.side == SIDE_BUY || U.t.side == SIDE_COVER ? fc - notional - fee
                 : U.t.side == SIDE_SHORT ? fc - notional * 0.5 - fee : fc + notional - fee;
    fmt_money(b3, after);
    gfx_text(c0, row, "Cash after", C_DIM, -1);
    gfx_text(c0 + 11, row++, b3, after < 0 ? C_DN : C_FG, -1);
    fmt_qty(b1, a, max_qty());
    if (row < end) gfx_textf(c0, row++, C_DIM, -1, "Max %s", b1);
    gfx_rows(end, TALL ? 2 : 1, C_BG);
    if (!TALL) gfx_rows(25, 1, C_BG);
    draw_keys(0, end + 1, "Up/Dn </> +-:qty Ent:send Esc:cancel");
}

/* ================= command line ================= */
/* ---- command history: the last 16 commands, Up/Down to recall ---- */
#define NHIST 16
static char hist[NHIST][52];
static int hist_n, hist_head;      /* ring: hist_head is the next slot to write */
static int hist_pos = -1;          /* -1 = editing a new line; else how far back */
static char draft[52];             /* what was typed before browsing */

static void hist_add(const char *line) {
    if (!line[0]) return;
    const char *last = hist_n ? hist[(hist_head + NHIST - 1) % NHIST] : "";
    if (!strcmp(last, line)) return;   /* no repeats in a row */
    snprintf(hist[hist_head], sizeof hist[0], "%.50s", line);
    hist_head = (hist_head + 1) % NHIST;
    if (hist_n < NHIST) hist_n++;
}

static void hist_show(void) {
    const char *src = hist_pos < 0 ? draft : hist[(hist_head + NHIST - 1 - hist_pos) % NHIST];
    strncpy(U.cmd, src, sizeof U.cmd - 1);
    U.cmd[sizeof U.cmd - 1] = 0;
    U.cmd_len = (int)strlen(U.cmd);
}

/* ---- typing help: the usage of the command being typed, tickers after a trade verb ---- */
static const char *const USAGE[][2] = {
    { "buy", "buy TK QTY|$AMT [@ P] [gtc] [sl P tp P] [twap N]" },
    { "sell", "sell TK QTY|all [@ P] [stop P] [trail PCT]" },
    { "short", "short TK QTY|$AMT [@ P]" },
    { "cover", "cover TK QTY|all [@ P]" },
    { "close", "close TK|all   close at market" },
    { "cancel", "cancel ID|all" },
    { "amend", "amend ID price P qty Q" },
    { "alert", "alert TK >|< PRICE" },
    { "goto", "goto TK   open an asset" },
    { "watch", "watch TK   add/remove on the watchlist" },
    { "bank", "bank [1-8]   open the Bank, pick a bank" },
    { "deposit", "deposit AMT|all [BANK]   no term, no fee" },
    { "withdraw", "withdraw AMT|all [BANK]" },
    { "borrow", "borrow AMT|max [TERM [monthly|yearly]] [@BANK]" },
    { "repay", "repay AMT|all [@BANK]   lines first" },
    { "save", "save SLOT" },
    { "load", "load SLOT" },
    { "speed", "speed x1.5 | speed 3s | speed max" },
    { "step", "step 6h | step 2d | step 1w" },
    { "heat", "heat   the heatmap" },
    { "fut", "fut   futures & currencies" },
    { "goal", "goal   scenario goal and progress" },
    { "review", "review   your trade review" },
    { "new", "new [SEED]   a new world" },
    { "help", "help [CMD]   the help pages, or one command" },
    { "tour", "tour   the five-step tour on/off" },
    { "/", "/COMMAND ...   admin: /help lists them" },
};
#define NUSAGE (int)(sizeof USAGE / sizeof USAGE[0])

static int verb_len(void) { int n = 0; while (U.cmd[n] && U.cmd[n] != ' ') n++; return n; }
/* the one command that starts with what was typed, or -1 */
static int verb_match(int *count) {
    int n = verb_len(), hit = -1, c = 0;
    if (!n) { if (count) *count = 0; return -1; }
    for (int i = 0; i < NUSAGE; i++) if (!strncasecmp(USAGE[i][0], U.cmd, n)) { if (hit < 0 || (int)strlen(USAGE[i][0]) == n) hit = i; c++; }
    if (count) *count = c;
    return hit;
}
static int trade_verb(void) {
    int n = verb_len();
    static const char *V[] = { "buy", "b", "sell", "s", "short", "cover", "close", "goto", "go", "watch", "alert" };
    for (unsigned i = 0; i < sizeof V / sizeof *V; i++) if ((int)strlen(V[i]) == n && !strncasecmp(V[i], U.cmd, n)) return 1;
    return 0;
}
static void cmd_hint(void) {
    gfx_rows(R_STAT, 1, C_PANEL);
    int n = verb_len();
    if (U.cmd[n] == ' ' && trade_verb()) {   /* tickers that start with what follows */
        const char *t = U.cmd + n + 1;
        int tl = 0; while (t[tl] && t[tl] != ' ') tl++;
        if (t[tl] == 0) {
            int c = 0;
            gfx_text(0, R_STAT, "tickers:", C_DIM, -1); c = 9;
            for (int i = 0; i < G.nassets && c < COLS - 5; i++) {
                const Asset *a = &G.a[i];
                if (a->delisted || asset_hidden(a) || strncasecmp(a->tk, t, tl)) continue;
                gfx_text(c, R_STAT, a->tk, asset_color(a), -1); c += (int)strlen(a->tk) + 1;
            }
            if (c == 9) gfx_text(c, R_STAT, "none match", C_DN, -1);
            return;
        }
    }
    if (U.cmd[0] == '/') { gfx_text(0, R_STAT, "admin: /cash 5k  /give TK 100  /bank 2 fail  /help", C_MAG, -1); return; }
    int cnt, v = verb_match(&cnt);
    if (v >= 0 && (cnt == 1 || U.cmd[n] == ' ')) gfx_text(0, R_STAT, USAGE[v][1], C_CYAN, -1);
    else if (cnt > 1) {
        int c = 0;
        for (int i = 0; i < NUSAGE && c < COLS - 6; i++)
            if (!strncasecmp(USAGE[i][0], U.cmd, n)) { gfx_text(c, R_STAT, USAGE[i][0], C_CYAN, -1); c += (int)strlen(USAGE[i][0]) + 1; }
    } else if (!n) gfx_text(0, R_STAT, "type a command. Tab completes, Up/Dn = last 16", C_DIM, -1);
    else gfx_text(0, R_STAT, "unknown here: Enter tries it anyway, or try help", C_DIM, -1);
}
/* Tab: finish the command word, or the ticker after a trade verb */
static void cmd_complete(void) {
    int n = verb_len();
    if (U.cmd[n] == ' ' && trade_verb()) {
        const char *t = U.cmd + n + 1;
        int tl = (int)strlen(t), hit = -1, c = 0;
        if (strchr(t, ' ')) return;
        for (int i = 0; i < G.nassets; i++)
            if (!G.a[i].delisted && !asset_hidden(&G.a[i]) && !strncasecmp(G.a[i].tk, t, tl)) { if (hit < 0) hit = i; c++; }
        if (c == 1) { snprintf(U.cmd + n + 1, sizeof U.cmd - n - 1, "%s ", G.a[hit].tk); U.cmd_len = (int)strlen(U.cmd); }
        return;
    }
    if (U.cmd[n]) return;
    int cnt, v = verb_match(&cnt);
    if (v >= 0 && cnt == 1) { snprintf(U.cmd, sizeof U.cmd, "%s ", USAGE[v][0]); U.cmd_len = (int)strlen(U.cmd); }
}

void cmd_draw(void) {
    cmd_hint();
    gfx_rows(R_KEYS, 1, C_SEL);
    gfx_textf(0, R_KEYS, C_HI, -1, ":%s_", U.cmd);
    if (hist_pos >= 0) gfx_textf(COLS - 6, R_KEYS, C_DIM, -1, "%2d/%-2d", hist_pos + 1, hist_n);
}

int cmd_key(int k) {
    if (k == K_ESC) { U.cmd_on = 0; hist_pos = -1; return 1; }
    if (k == K_ENTER) {
        U.cmd_on = 0; hist_pos = -1;
        char line[64]; strcpy(line, U.cmd);
        hist_add(line);
        run_command(line);
        return 1;
    }
    if (k == K_UP) {
        if (hist_pos < 0) strcpy(draft, U.cmd);
        if (hist_pos < hist_n - 1) { hist_pos++; hist_show(); }
        return 1;
    }
    if (k == K_DOWN) {
        if (hist_pos >= 0) { hist_pos--; hist_show(); }
        return 1;
    }
    if (k == K_TAB) { cmd_complete(); return 1; }
    if (k == K_BS) { if (U.cmd_len) U.cmd[--U.cmd_len] = 0; else { U.cmd_on = 0; hist_pos = -1; } return 1; }
    if (k >= 32 && k < 127 && U.cmd_len < 50) { U.cmd[U.cmd_len++] = (char)k; U.cmd[U.cmd_len] = 0; }
    return 1;
}

/* ---- parsing helpers ---- */
static int ntok;
static char *tok[16];

static int eq(const char *a, const char *b) {
    if (!a) return 0;
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
    return !*a && !*b;
}

static int asset_arg(int i) {
    if (i >= ntok) return -1;
    int ai = find_asset(tok[i]);
    if (ai < 0) ui_msg(C_DN, "Unknown ticker '%s'", tok[i]);
    return ai;
}


/* help CMD: the usage line of one command */
static const char *cmd_usage(const char *c) {
    static const char *const AL[][2] = { { "b", "buy" }, { "s", "sell" }, { "dep", "deposit" }, { "wd", "withdraw" }, { "go", "goto" }, { "admin", "/" } };
    for (unsigned i = 0; i < sizeof AL / sizeof *AL; i++) if (!strcasecmp(AL[i][0], c)) c = AL[i][1];
    for (int i = 0; i < NUSAGE; i++) if (!strcasecmp(USAGE[i][0], c)) return USAGE[i][1];
    return NULL;
}

static void trade_cmd(int side) {
    /* side TICK qty|$amt|all [@ price] [gtc] [stop P] [trail N] [twap N] [sl P] [tp P] */
    if (ntok > 1 && find_asset(tok[1]) < 0 && drv_command(side, tok[1], ntok > 2 ? tok[2] : NULL)) return;
    int ai = asset_arg(1);
    if (ai < 0) return;
    const Asset *a = &G.a[ai];
    if (ntok < 3) { ticket_open(ai, side); return; }
    Order o = {0};
    o.owner = 0; o.asset = ai; o.side = side; o.type = OT_MARKET;
    float px_ref = is_buy(side) ? ask_of(a) : bid_of(a);
    const char *qs = tok[2];
    int dollars = 0, all = 0;
    float qv = 0;
    if (eq(qs, "all") || eq(qs, "max")) all = 1;
    else if (qs[0] == '$') { double d; if (!money_arg(qs, &d)) { ui_msg(C_DN, "'%s' is not an amount", qs); return; } dollars = 1; qv = (float)d; }
    else { double d; if (!money_arg(qs, &d) || !(d > 0)) { ui_msg(C_DN, "'%s' is not a quantity (e.g. 50, 2.5k, 1m)", qs); return; } qv = (float)d; }
    for (int i = 3; i < ntok; i++) {
        if ((eq(tok[i], "@") || eq(tok[i], "at") || eq(tok[i], "limit")) && i + 1 < ntok) { o.type = OT_LIMIT; o.price = (float)atof(tok[++i]); }
        else if (tok[i][0] == '@' && tok[i][1]) { o.type = OT_LIMIT; o.price = (float)atof(tok[i] + 1); }
        else if (eq(tok[i], "gtc")) o.gtc = 1;
        else if (eq(tok[i], "stop") && i + 1 < ntok) { o.type = OT_STOP; o.stop = (float)atof(tok[++i]); }
        else if (eq(tok[i], "trail") && i + 1 < ntok) { o.type = OT_TRAIL; o.trail = (float)atof(tok[++i]) / 100; }
        else if (eq(tok[i], "twap") && i + 1 < ntok) { o.type = OT_TWAP; o.twap_n = (uint8_t)atoi(tok[++i]); }
        else if (eq(tok[i], "sl") && i + 1 < ntok) o.sl = (float)atof(tok[++i]);
        else if (eq(tok[i], "tp") && i + 1 < ntok) o.tp = (float)atof(tok[++i]);
        else { ui_msg(C_DN, "Don't understand '%s'", tok[i]); return; }
    }
    if (o.type == OT_LIMIT) px_ref = o.price;
    if (all) {
        float p = G.ppos[ai];
        if (side == SIDE_SELL) qv = p > 0 ? p : 0;
        else if (side == SIDE_COVER) qv = p < 0 ? -p : 0;
        else qv = max_affordable(0, ai, side);
    } else if (dollars) qv = px_ref > 0 ? qv / px_ref : 0;
    o.qty = qty_round(0, ai, side, qv);
    char res[64];
    uint32_t id = place_order(&o, res, sizeof res);
    ui_msg(id ? C_UP : C_DN, "%s", res);
}

static const char *admin_line;   /* the command as typed, for the news log */

static int ieq_prefix(const char *a, const char *b) {   /* a starts b, any case */
    for (; *a; a++, b++) if (!*b || tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return 1;
}

static int broker_arg(int i) {
    if (i >= ntok) { ui_msg(C_DN, "Which broker? (first word of its name)"); return -1; }
    for (int w = 1; w <= G.nbrokers; w++)
        if (G.acc[w].active && ieq_prefix(tok[i], G.acc[w].name)) return w;
    ui_msg(C_DN, "No broker called '%s'", tok[i]);
    return -1;
}

static void give_units(int ai, double q) {
    Asset *a = &G.a[ai];
    double old = G.ppos[ai], nw = old + q;
    if (old == 0 || (old > 0) == (q > 0)) G.pavg[ai] = (float)((fabs(old) * G.pavg[ai] + fabs(q) * a->price) / fabs(nw));
    else if ((nw > 0) != (old > 0) && nw != 0) G.pavg[ai] = a->price;
    double so = old < 0 ? -old : 0, sn = nw < 0 ? -nw : 0;
    a->short_int += sn - so; if (a->short_int < 0) a->short_int = 0;
    a->retail_pos -= q;                     /* the units come from the crowd */
    G.ppos[ai] = nw;
    if (fabs(nw) < 1e-7) { G.ppos[ai] = 0; G.pavg[ai] = 0; }
}

static void clear_player(void) {
    Account *me = &G.acc[0];
    cancel_matching(0, -1);
    for (int i = 0; i < G.nassets; i++) if (G.ppos[i] != 0) {
        double q = G.ppos[i];
        me->cash += q * G.a[i].price;
        give_units(i, -q);
    }
    for (int k = 0; k < MAX_OPTS; k++) if (G.opt[k].active) {
        OptPos *o = &G.opt[k];
        me->cash += (double)opt_bid(o->asset, o->call, o->strike, o->expiry) * o->qty * OPT_MULT;
        o->active = 0;
    }
}

static void fair_list(void) {
    static int idx[MAX_ASSETS]; int n = 0;
    for (int i = 0; i < G.nassets; i++) if (!G.a[i].delisted && !G.a[i].stable) idx[n++] = i;
    for (int i = 1; i < n; i++) {            /* sort by price / fair */
        int v = idx[i], j = i - 1;
        float kv = G.a[v].price / G.a[v].fair;
        while (j >= 0 && G.a[idx[j]].price / G.a[idx[j]].fair > kv) { idx[j + 1] = idx[j]; j--; }
        idx[j + 1] = v;
    }
    for (int k = 0; k < 3 && k < n; k++) {
        const Asset *x = &G.a[idx[n - 1 - k]];
        add_news(NO_ASSET, -1, "Fair value: %s trades %.0f%% ABOVE fair", x->tk, (x->price / x->fair - 1) * 100);
    }
    for (int k = 0; k < 3 && k < n; k++) {
        const Asset *x = &G.a[idx[k]];
        add_news(NO_ASSET, 1, "Fair value: %s trades %.0f%% below fair", x->tk, (1 - x->price / x->fair) * 100);
    }
    ui_msg(C_MAG, "Most mispriced assets listed in News (4)");
}

/* "18m", "5y", "30y" or a bare number of months: 1..360, else 0 */
static int term_months(const char *t) {
    char *e; long n = strtol(t, &e, 10);
    if (e == t) return 0;
    if (*e == 'y' || *e == 'Y') { n *= 12; e++; }
    else if (*e == 'm' || *e == 'M') e++;
    if (*e) return 0;
    return n >= 1 && n <= MAX_TERM_MONTHS ? (int)n : 0;
}

/* "5000", "$5,000", "5k", "2.5m", "1b", "3t", "1qa": 1 if it was money */
int money_arg(const char *t, double *v) {
    char b[24]; int n = 0;
    if (*t == '$') t++;
    for (; *t && n < 22; t++) if (*t != ',') b[n++] = *t;
    b[n] = 0;
    char *e; double x = strtod(b, &e);
    if (e == b) return 0;
    /* the suffixes the screens show: K M B T Qa Qi Sx, any case */
    static const struct { const char *s; double m; } SUF[] = {
        { "k", 1e3 }, { "m", 1e6 }, { "b", 1e9 }, { "t", 1e12 }, { "qa", 1e15 }, { "qi", 1e18 }, { "sx", 1e21 } };
    if (*e) {
        int hit = 0;
        for (int i = 0; i < 7 && !hit; i++) if (!strcasecmp(e, SUF[i].s)) { x *= SUF[i].m; hit = 1; }
        if (!hit) return 0;
    }
    if (!isfinite(x)) return 0;
    *v = x;
    return 1;
}
/* a bank: "@2", "#2", "b2" or "bank2"; with bare_ok also a plain 1-8. 0-based, or -1 */
static int bank_tok(const char *t, int bare_ok) {
    if (*t == '@' || *t == '#') t++;
    else if ((t[0] == 'b' || t[0] == 'B') && !strncasecmp(t, "bank", 4)) t += 4;
    else if ((t[0] == 'b' || t[0] == 'B') && t[1] >= '1' && t[1] <= '9' && !t[2]) t++;
    else if (!bare_ok) return -1;
    return t[0] >= '1' && t[0] < '1' + NBANKS && !t[1] ? t[0] - '1' : -1;
}

static void admin_cmd(void) {
    if (ntok < 2 || eq(tok[1], "help")) {
        ui_msg(C_MAG, "The admin menu (F10). Help has them all too");
        admin_open();
        return;
    }
    const char *c = tok[1];
    if (eq(c, "log")) {
        ui_msg(C_MAG, G.cheated ? "%d admin command%s used (logged in News)" : "No admin commands used",
               G.cheated, G.cheated == 1 ? "" : "s");
        return;
    }
    if (G.cheated < 255) G.cheated++;
    add_news(NO_ASSET, 0, "Admin: %.52s", admin_line);
    float pct;

    /* ---- the originals ---- */
    if (eq(c, "cash") && ntok > 2) {
        double v; if (!money_arg(tok[2], &v)) { ui_msg(C_DN, "/cash AMT (5000, 5k, -2m)"); return; }
        if (!(fabs(v) <= 1e12)) { ui_msg(C_DN, "Up to 1,000,000,000,000 at a time"); return; }
        G.acc[0].cash += v; ui_msg(C_MAG, "Cash adjusted"); return;
    }
    /* ---- the banks ---- */
    if (eq(c, "loan") && ntok > 2) {     /* /loan N [@B]: set your credit line at a bank */
        double v; int bk = ntok > 3 ? bank_tok(tok[3], 1) : U.ksel;
        if (!money_arg(tok[2], &v) || !(v >= 0 && v <= 1e12) || bk < 0) { ui_msg(C_DN, "/loan AMT [BANK]"); return; }
        G.acc[0].cash += v - G.bk_line[bk]; G.bk_line[bk] = v; ui_msg(C_MAG, "Credit line at bank %d set", bk + 1); return;
    }
    if (eq(c, "credit") && ntok > 2) {
        for (int g = CR_AAA; g <= CR_CCC; g++)
            if (eq(tok[2], credit_name(g))) { G.credit = (uint8_t)g; G.credit_clock = 0; ui_msg(C_MAG, "Credit %s", credit_name(g)); return; }
        ui_msg(C_DN, "Grade AAA AA A BBB BB B or CCC"); return;
    }
    if (eq(c, "deposit") && ntok > 2) {  /* a deposit the admin pays for */
        double v; int bk = ntok > 3 ? bank_tok(tok[3], 1) : U.ksel;
        if (!money_arg(tok[2], &v) || !(v >= 1 && v <= 1e12) || bk < 0) { ui_msg(C_DN, "/deposit AMT [BANK]"); return; }
        G.bk_dep[bk] += v; ui_msg(C_MAG, "Deposit added at bank %d", bk + 1); return;
    }
    if (eq(c, "tloan") && ntok > 3) {    /* a term loan past the limit and the grade */
        double v; int mo = term_months(tok[3]), pay = TP_END, bk = U.ksel;
        for (int i = 4; i < ntok; i++) {
            if (eq(tok[i], "monthly")) pay = TP_MONTH; else if (eq(tok[i], "yearly")) pay = TP_YEAR;
            else if (bank_tok(tok[i], 1) >= 0) bk = bank_tok(tok[i], 1);
        }
        if (!money_arg(tok[2], &v) || !(v > 0 && v <= 1e12) || mo <= 0) { ui_msg(C_DN, "/tloan AMT TERM [monthly|yearly] [BANK]"); return; }
        int k = 0; while (k < MAX_TLOANS && G.tl_amt[k] > 0) k++;
        if (k == MAX_TLOANS) { ui_msg(C_DN, "All 4 term loan slots are in use"); return; }
        G.tl_amt[k] = v; G.tl_rate[k] = bank_term_rate(bk, mo); G.tl_bank[k] = (uint8_t)bk; G.tl_start[k] = (int16_t)G.day;
        G.tl_days[k] = (int16_t)(mo * DAYS_PER_MONTH); G.tl_pay[k] = (uint8_t)(pay == TP_YEAR && mo < 12 ? TP_MONTH : pay);
        G.acc[0].cash += v; ui_msg(C_MAG, "Term loan added at bank %d", bk + 1); return;
    }
    if (eq(c, "forgive")) {              /* /forgive [all|lines|N]: N = the Nth term loan listed */
        const char *w = ntok > 2 ? tok[2] : "all";
        double before = bank_debt();
        if (eq(w, "all") || eq(w, "lines") || eq(w, "line")) memset(G.bk_line, 0, sizeof G.bk_line);
        if (eq(w, "all")) memset(G.tl_amt, 0, sizeof G.tl_amt);
        else if (!eq(w, "lines") && !eq(w, "line")) {
            int n = atoi(w), seen = 0;
            for (int k = 0; k < MAX_TLOANS; k++) if (G.tl_amt[k] > 0 && ++seen == n) G.tl_amt[k] = 0;
        }
        char m[24]; fmt_money(m, before - bank_debt());
        ui_msg(C_MAG, "Forgiven %s", m);
        return;
    }
    if (eq(c, "freeloans")) { G.bank_free = !G.bank_free; ui_msg(C_MAG, "Loan interest %s", G.bank_free ? "OFF" : "ON"); return; }
    if (eq(c, "loancall")) {
        if (bank_debt() <= 0) { ui_msg(C_DN, "No debt to call"); return; }
        bank_call(); return;
    }
    if (eq(c, "bankreset")) {            /* no deposits or debt anywhere, grade A */
        memset(G.bk_dep, 0, sizeof G.bk_dep); memset(G.bk_line, 0, sizeof G.bk_line); memset(G.tl_amt, 0, sizeof G.tl_amt);
        memset(G.bk_earned, 0, sizeof G.bk_earned);
        G.credit = CR_A; G.credit_clock = 0; G.loan_calls = 0;
        G.bank_int_in = G.bank_int_out = 0; G.bank_free = 0;
        ui_msg(C_MAG, "Banks reset (deposits and loans gone; cash kept)"); return;
    }
    if (eq(c, "banks") || (eq(c, "bank") && ntok > 2 && eq(tok[2], "new"))) {   /* eight new banks; balances keep their slots */
        G.bk_ready = 0; bank_setup(0); U.screen = SCR_BANK; ui_msg(C_MAG, "Eight new banks"); return;
    }
    if (eq(c, "bank") && ntok > 3) {     /* /bank N rate dep|loan PCT|market, /bank N fail, /bank N tie TK */
        int bk = bank_tok(tok[2], 1);
        if (bk < 0) { ui_msg(C_DN, "Bank 1 to 8"); return; }
        if (eq(tok[3], "fail")) { bank_fail(bk); return; }
        if (eq(tok[3], "tie") && ntok > 4) {
            int ai = asset_arg(4); if (ai < 0) return;
            if (!bank_can_tie(ai)) { ui_msg(C_DN, "A bank ties to a finance stock or an ETF"); return; }
            bank_tie(bk, ai); ui_msg(C_MAG, "Bank %d is now %.30s", bk + 1, bank_name(bk)); return;
        }
        if (eq(tok[3], "rate") && ntok > 5) {
            float *f = eq(tok[4], "dep") || eq(tok[4], "deposit") ? &G.bk_dep_fix[bk] : eq(tok[4], "loan") ? &G.bk_loan_fix[bk] : NULL;
            if (!f) { ui_msg(C_DN, "/bank N rate dep|loan PCT|market"); return; }
            if (eq(tok[5], "market")) { *f = 0; ui_msg(C_MAG, "Bank %d follows the market again", bk + 1); return; }
            float pct = (float)atof(tok[5]);
            if (!(pct > 0 && pct <= 100)) { ui_msg(C_DN, "Rate above 0 and up to 100%%"); return; }
            *f = pct / 100; ui_msg(C_MAG, "Bank %d %s rate fixed at %.2f%%", bk + 1, f == &G.bk_dep_fix[bk] ? "deposit" : "loan", pct);
            return;
        }
        ui_msg(C_DN, "/bank N rate dep|loan PCT|market, fail, tie TK"); return;
    }
    if (eq(c, "nomargin")) { G.nomargin = !G.nomargin; ui_msg(C_MAG, "Margin calls %s", G.nomargin ? "OFF" : "ON"); return; }
    if (eq(c, "freetrade")) { G.freetrade = !G.freetrade; ui_msg(C_MAG, "Commission %s", G.freetrade ? "OFF" : "ON"); return; }
    if (eq(c, "reveal")) { G.reveal = !G.reveal; ui_msg(C_MAG, "Fair values %s", G.reveal ? "shown" : "hidden"); return; }
    if (eq(c, "price") && ntok > 3) {
        int ai = asset_arg(2); if (ai < 0) return;
        Asset *a = &G.a[ai];
        if (a->stable) { ui_msg(C_DN, "A stablecoin's peg can't be repriced"); return; }
        float p = (float)atof(tok[3]);
        if (!(p > 0 && p < 1e9f)) { ui_msg(C_DN, "Price must be above 0 and below 1,000,000,000"); return; }
        a->mid = p; a->price = tick_round(a, p);
        if (is_fund(a)) a->fair = a->mid;              /* a fund is priced from its value */
        if (a->price > a->hi) a->hi = a->price;
        if (a->price < a->lo) a->lo = a->price;
        ui_msg(C_MAG, "%s set to %s", a->tk, tok[3]);
        return;
    }
    if (eq(c, "bankrupt") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (!is_stock(&G.a[ai])) { ui_msg(C_DN, "Only stocks can go bankrupt"); return; }
        force_bankrupt(ai);
        ui_msg(C_MAG, "%s is bankrupt", G.a[ai].tk);
        return;
    }
    if ((eq(c, "pump") || eq(c, "dump")) && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        pct = ntok > 3 ? fabsf((float)atof(tok[3])) : 25;
        if (!(pct >= 1 && pct <= 1000)) { ui_msg(C_DN, "Size from 1 to 1000 (percent)"); return; }
        force_pump(ai, eq(c, "pump") ? pct : -fabsf(pct));
        return;
    }
    if (eq(c, "earnings") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (!is_stock(&G.a[ai])) { ui_msg(C_DN, "Only stocks report earnings"); return; }
        force_earnings(ai); return;
    }
    if (eq(c, "news") && ntok > 3) {
        pct = (float)atof(tok[3]);
        if (!(pct > -95 && pct <= 1000)) { ui_msg(C_DN, "Shock from -94 to 1000 (percent)"); return; }
        char head[60];
        if (eq(tok[2], "market")) { snprintf(head, sizeof head, "Market-wide shock: %+.0f%%", pct); admin_news(-1, 0, 2, pct, head); return; }
        if (eq(tok[2], "crypto")) { snprintf(head, sizeof head, "Crypto-wide shock: %+.0f%%", pct); admin_news(-1, 0, 3, pct, head); return; }
        for (int s = 0; s < NUM_STOCK_SECTORS; s++) if (eq(tok[2], sector_name(s))) {
            snprintf(head, sizeof head, "%s sector shock: %+.0f%%", sector_name(s), pct); admin_news(-1, s, 1, pct, head); return;
        }
        int ai = asset_arg(2); if (ai < 0) return;
        snprintf(head, sizeof head, "%s: surprise news (%+.0f%%)", G.a[ai].tk, pct);
        admin_news(ai, 0, 0, pct, head);
        return;
    }

    /* ---- market & time ---- */
    if (eq(c, "crash") || eq(c, "boom")) {
        pct = ntok > 2 ? fabsf((float)atof(tok[2])) : 20;
        if (!(pct > 0 && pct < 95)) { ui_msg(C_DN, "Use a size from 1 to 94 (percent)"); return; }
        if (eq(c, "crash")) pct = -pct;
        char head[60];
        snprintf(head, sizeof head, pct < 0 ? "MARKET CRASH: stocks plunge %.0f%%" : "MARKET BOOM: stocks soar %.0f%%", fabsf(pct));
        admin_news(-1, 0, 2, pct, head);
        if (CFG.f_crypto) admin_news(-1, 0, 3, clampf(pct * 1.5f, -90, 1000), pct < 0 ? "Crypto follows the crash down" : "Crypto joins the boom");
        G.m.sentiment = clampf(G.m.sentiment + (pct < 0 ? -0.6f : 0.6f), -1, 1);
        ui_msg(C_MAG, "%s %.0f%%", pct < 0 ? "Crash" : "Boom", fabsf(pct));
        return;
    }
    if (eq(c, "phase") && ntok > 2) {
        for (int p = 0; p < NUM_PHASES; p++) if (ieq_prefix(tok[2], phase_name(p))) {
            G.m.phase = (uint8_t)p; G.m.phase_left = 60;
            ui_msg(C_MAG, "Economy now in %s", phase_name(p));
            return;
        }
        ui_msg(C_DN, "Phases: expansion peak contraction trough recovery");
        return;
    }
    if (eq(c, "rate") && ntok > 2) {
        float r = (float)atof(tok[2]);
        if (!(r >= 0 && r <= 25)) { ui_msg(C_DN, "Rate from 0 to 25 (percent)"); return; }
        G.m.rate = r / 100;
        for (int i = 0; i < G.nassets; i++) recompute_fair(&G.a[i]);
        ui_msg(C_MAG, "Policy rate set to %.2f%%", r);
        return;
    }
    if (eq(c, "skip") && ntok > 2) {
        int d = atoi(tok[2]);
        if (d < 1 || d > 252) { ui_msg(C_DN, "Skip 1 to 252 days"); return; }
        ui_msg(C_MAG, "Skipping %d days...", d);
        int target = G.day + d;
        while (G.day < target) sim_tick();
        EV.flags = 0; EV.msg[0] = 0;
        ui_msg(C_MAG, "Skipped %d days", d);
        return;
    }
    if (eq(c, "halt") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        int h = ntok > 3 ? atoi(tok[3]) : HOURS_PER_DAY;
        if (h < 1) h = 1;
        if (h > 250) h = 250;
        G.a[ai].halted = (uint8_t)h;
        ui_msg(C_MAG, "%s halted for %d hours", G.a[ai].tk, h);
        return;
    }
    if (eq(c, "unhalt") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (G.a[ai].delisted) { ui_msg(C_DN, "%s is delisted", G.a[ai].tk); return; }
        G.a[ai].halted = 0;
        ui_msg(C_MAG, "%s trades again", G.a[ai].tk);
        return;
    }
    if (eq(c, "vol") && ntok > 3) {
        int ai = asset_arg(2); if (ai < 0) return;
        float v = (float)atof(tok[3]);
        if (!(v >= 1 && v <= 300)) { ui_msg(C_DN, "Volatility 1 to 300 (percent a year)"); return; }
        G.a[ai].vol = v / 100;
        ui_msg(C_MAG, "%s volatility now %.0f%%", G.a[ai].tk, v);
        return;
    }
    if (eq(c, "freeze")) { G.frozen = !G.frozen; ui_msg(C_MAG, G.frozen ? "Prices frozen (/freeze again to thaw)" : "Prices move again"); return; }
    if (eq(c, "day") && ntok > 2) {
        int d = atoi(tok[2]);
        if (d < G.day + 1) { ui_msg(C_DN, "Time only goes forward (use skip, or a day after %d)", G.day + 1); return; }
        if (d > 30000) { ui_msg(C_DN, "Too far ahead"); return; }
        G.day = d - 1;
        ui_msg(C_MAG, "Calendar moved to day %d", d);
        return;
    }

    /* ---- corporate events ---- */
    if (eq(c, "ipo")) {
        int ai = admin_ipo();
        if (ai < 0) ui_msg(C_DN, "No empty slot: bankrupt or take over a company first");
        else ui_msg(C_MAG, "%s lists today", G.a[ai].tk);
        return;
    }
    if (eq(c, "takeover") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (!is_stock(&G.a[ai])) { ui_msg(C_DN, "Only stocks can be taken over"); return; }
        pct = ntok > 3 ? (float)atof(tok[3]) : 30;
        if (!(pct >= -50 && pct <= 300)) { ui_msg(C_DN, "Premium from -50 to 300 (percent)"); return; }
        char tk[8]; strcpy(tk, G.a[ai].tk);
        force_takeover(ai, pct);
        ui_msg(C_MAG, "%s taken over at a %+.0f%% premium", tk, pct);
        return;
    }
    if (eq(c, "split") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (G.a[ai].stable || is_fund(&G.a[ai])) { ui_msg(C_DN, "Stablecoins and funds don't split"); return; }
        double f = ntok > 3 ? atof(tok[3]) : 2;
        if (ntok > 3 && strchr(tok[3], ':')) {            /* 1:10 = reverse split */
            double x = atof(tok[3]), y = atof(strchr(tok[3], ':') + 1);
            f = y > 0 ? x / y : 0;
        }
        if (!(f >= 0.01 && f <= 100) || fabs(f - 1) < 1e-9) { ui_msg(C_DN, "Split 2..100 for 1, or 1:2..1:100 reverse"); return; }
        force_split(ai, f);
        ui_msg(C_MAG, "%s split, price now %.2f", G.a[ai].tk, G.a[ai].price);
        return;
    }
    if (eq(c, "dividend") && ntok > 3) {
        int ai = asset_arg(2); if (ai < 0) return;
        float d = (float)atof(tok[3]);
        if (!is_stock(&G.a[ai]) || !(d > 0 && d < G.a[ai].price)) { ui_msg(C_DN, "A stock and an amount below its price"); return; }
        G.a[ai].div_amt = d; G.a[ai].div_day = (int16_t)G.day;
        add_news(ai, 1, "%s declares a special %s%.2f dividend, paid today", G.a[ai].tk, CUR, d);
        ui_msg(C_MAG, "%s pays %.2f a share at the close", G.a[ai].tk, d);
        return;
    }
    if (eq(c, "crisis") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (!is_stock(&G.a[ai]) || G.a[ai].distress) { ui_msg(C_DN, "Only a healthy stock can enter a crisis"); return; }
        force_crisis(ai);
        ui_msg(C_MAG, "%s is in a debt crisis", G.a[ai].tk);
        return;
    }
    if (eq(c, "rename") && ntok > 3) {
        int ai = asset_arg(2); if (ai < 0) return;
        char nt[6] = { 0 };
        int len = (int)strlen(tok[3]);
        if (len < 1 || len > 5) { ui_msg(C_DN, "Tickers are 1 to 5 letters"); return; }
        for (int i = 0; i < len; i++) {
            if (!isalnum((unsigned char)tok[3][i])) { ui_msg(C_DN, "Letters and digits only"); return; }
            nt[i] = (char)toupper((unsigned char)tok[3][i]);
        }
        int other = find_asset(nt);
        if (other >= 0 && other != ai) { ui_msg(C_DN, "%s is taken", nt); return; }
        char old[6]; strcpy(old, G.a[ai].tk);
        strcpy(G.a[ai].tk, nt);
        if (ntok > 4) {
            char nm[22] = { 0 };
            for (int i = 4; i < ntok; i++) {
                if (i > 4) strncat(nm, " ", sizeof nm - strlen(nm) - 1);
                strncat(nm, tok[i], sizeof nm - strlen(nm) - 1);
            }
            strcpy(G.a[ai].name, nm);
        }
        add_news(ai, 0, "%s is now %s (%s)", old, nt, G.a[ai].name);
        ui_msg(C_MAG, "%s renamed %s", old, nt);
        return;
    }

    /* ---- player & brokers ---- */
    if (eq(c, "give") && ntok > 3) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (G.a[ai].delisted) { ui_msg(C_DN, "%s is delisted", G.a[ai].tk); return; }
        double rq = atof(tok[3]);
        if (!(fabs(rq) <= 1e9)) { ui_msg(C_DN, "Up to 1,000,000,000 units"); return; }
        double q = lot_round(&G.a[ai], fabsf((float)rq));
        if (atof(tok[3]) < 0) q = -q;
        if (q == 0) { ui_msg(C_DN, "Give a quantity (negative = short)"); return; }
        give_units(ai, q);
        ui_msg(C_MAG, "You now hold %.6g %s", G.ppos[ai], G.a[ai].tk);
        return;
    }
    if (eq(c, "clear")) { clear_player(); ui_msg(C_MAG, "All positions closed at market prices"); return; }
    if (eq(c, "resetstats")) {
        Account *me = &G.acc[0];
        double e = equity_of(0);
        me->realized = me->fees = 0; me->trades = 0; me->start = e; me->eq_prev = e;
        G.start_cash = e; G.peak_eq = e;
        ui_msg(C_MAG, "Stats reset: returns now count from today");
        return;
    }
    if (eq(c, "broker") && ntok > 2) {
        if (eq(tok[2], "add")) {
            int w = -1;
            for (int i = 1; i <= G.nbrokers; i++) if (!G.acc[i].active) { w = i; break; }
            if (w < 0 && G.nbrokers < MAX_BROKERS) w = ++G.nbrokers;
            if (w < 0) { ui_msg(C_DN, "Already %d brokers, the most", MAX_BROKERS); return; }
            int st = -1;
            if (ntok > 3) for (int k = 0; k < NUM_STRATS; k++) if (ieq_prefix(tok[3], strat_name(k))) st = k;
            broker_init(&G.acc[w], st >= 0 ? st : rnd_int(NUM_STRATS));
            add_news(NO_ASSET, 0, "New fund opens: %s (%s)", G.acc[w].name, strat_name(G.acc[w].strat));
            ui_msg(C_MAG, "Added %s", G.acc[w].name);
            return;
        }
        int w = broker_arg(2); if (w < 0) return;
        if (ntok > 4 && eq(tok[3], "cash")) {
            double v = atof(tok[4]);
            if (!(v >= 0 && v <= 1e12)) { ui_msg(C_DN, "Cash from 0 to 1,000,000,000,000"); return; }
            G.acc[w].cash = v;
            ui_msg(C_MAG, "%s cash set", G.acc[w].name);
            return;
        }
        if (ntok > 3 && eq(tok[3], "remove")) {
            broker_liquidate(w);
            G.acc[w].active = 0;
            add_news(NO_ASSET, -1, "%s closes its doors", G.acc[w].name);
            ui_msg(C_MAG, "%s removed", G.acc[w].name);
            return;
        }
        ui_msg(C_DN, "broker NAME cash N | broker NAME remove | broker add [strategy]");
        return;
    }

    /* ---- rates, bonds and crypto events ---- */
    if (eq(c, "yield") && ntok > 3) {
        int w = eq(tok[2], "2y") ? 0 : eq(tok[2], "10y") ? 1 : eq(tok[2], "hy") ? 2 : -1;
        float v = (float)atof(tok[3]);
        if (w < 0 || !(v >= 0.05f && v <= 25)) { ui_msg(C_DN, "yield 2y|10y|hy PERCENT (0.05 to 25)"); return; }
        admin_yield(w, v / 100);
        ui_msg(C_MAG, "%s yield set to %.2f%%: bonds and stocks repriced", tok[2], v);
        return;
    }
    if (eq(c, "invert")) {
        admin_yield(1, G.m.y2 - (ntok > 2 ? (float)atof(tok[2]) / 100 : 0.005f));
        ui_msg(C_MAG, "Yield curve inverted: 10Y %.2f%% under 2Y %.2f%%", G.m.y10 * 100, G.m.y2 * 100);
        return;
    }
    if (eq(c, "depeg")) {
        pct = ntok > 2 ? (float)atof(tok[2]) : -20;
        if (!(pct >= -90 && pct <= 0)) { ui_msg(C_DN, "depeg PERCENT (-90 to 0; 0 restores the peg)"); return; }
        if (!admin_depeg(pct / 100)) { ui_msg(C_DN, "No stablecoin in this world"); return; }
        ui_msg(C_MAG, pct < 0 ? "Stablecoin knocked off its peg" : "Stablecoin back on its peg");
        return;
    }
    if ((eq(c, "unlock") || eq(c, "burn") || eq(c, "halving") || eq(c, "hype")) && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        Asset *a = &G.a[ai];
        if (!a->crypto || a->stable) { ui_msg(C_DN, "Pick a coin (not the stablecoin)"); return; }
        if (eq(c, "hype")) {
            float h = ntok > 3 ? (float)atof(tok[3]) : 1;
            if (!(h >= -1 && h <= 1)) { ui_msg(C_DN, "hype COIN -1..1"); return; }
            admin_coin(ai, 3, h);
            ui_msg(C_MAG, "%s hype set to %+.1f", a->tk, h);
            return;
        }
        int kind = eq(c, "unlock") ? 0 : eq(c, "halving") ? 1 : 2;
        pct = ntok > 3 ? (float)atof(tok[3]) : kind == 0 ? 10 : 2;
        if (!(pct > 0 && pct <= 90)) { ui_msg(C_DN, "%s COIN [PERCENT 0-90]", c); return; }
        admin_coin(ai, kind, pct / 100);
        ui_msg(C_MAG, "%s: %s done", a->tk, c);
        return;
    }

    /* ---- utility ---- */
    if (eq(c, "undo")) {
        if (admin_undo()) ui_msg(C_MAG, "Your last trade was undone (prices stay where they are)");
        else ui_msg(C_DN, "Nothing to undo");
        return;
    }
    if (eq(c, "fair")) {
        if (ntok < 3) { fair_list(); return; }
        int ai = asset_arg(2); if (ai < 0) return;
        const Asset *a = &G.a[ai];
        char p1[16], p2[16]; fmt_price(p1, a->fair); fmt_price(p2, a->price);
        ui_msg(C_MAG, "%s fair %s, price %s (%+.0f%%)", a->tk, p1, p2, (a->price / a->fair - 1) * 100);
        return;
    }
    ui_msg(C_DN, "Unknown admin command (/help lists them)");
}

void run_command(const char *line_in) {
    admin_line = line_in;
    static char line[64];
    strncpy(line, line_in, sizeof line - 1);
    line[sizeof line - 1] = 0;
    ntok = 0;
    for (char *p = strtok(line, " "); p && ntok < 15; p = strtok(NULL, " ")) tok[ntok++] = p;
    if (!ntok) return;
    /* "/cash 100" is an admin command: tok[0] = "/", tok[1] = "cash" */
    if (tok[0][0] == '/') {
        static char slash[] = "/";
        if (tok[0][1]) { memmove(tok + 1, tok, sizeof tok[0] * ntok); ntok++; tok[1] = tok[0] + 1; }
        tok[0] = slash;
    }
    const char *c = tok[0];
    if (eq(c, "buy") || eq(c, "b")) trade_cmd(SIDE_BUY);
    else if (eq(c, "sell") || eq(c, "s")) trade_cmd(SIDE_SELL);
    else if (eq(c, "short")) trade_cmd(SIDE_SHORT);
    else if (eq(c, "cover")) trade_cmd(SIDE_COVER);
    else if (eq(c, "close")) {
        if (ntok > 1 && eq(tok[1], "all")) {
            int n = 0;
            for (int i = 0; i < G.nassets; i++) {
                float p = G.ppos[i], avg;
                if (!p) continue;
                cancel_matching(0, i);
                if (execute(0, i, p > 0 ? SIDE_SELL : SIDE_COVER, fabsf(p), 0, &avg) > 0) n++;
            }
            for (int i = 0; i < NUM_DRV; i++) if (G.d[i].qty) { char m[64]; if (drv_trade(i, -G.d[i].qty, m, sizeof m)) n++; }
            ui_msg(C_UP, "Closed %d positions", n);
        } else {
            if (ntok > 1 && find_asset(tok[1]) < 0 && drv_close_cmd(tok[1])) return;
            int ai = asset_arg(1); if (ai < 0) return;
            float p = G.ppos[ai], avg;
            if (!p) { ui_msg(C_DN, "No position in %s", G.a[ai].tk); return; }
            cancel_matching(0, ai);
            float f = execute(0, ai, p > 0 ? SIDE_SELL : SIDE_COVER, fabsf(p), 0, &avg);
            char q[16], pr[16]; fmt_qty(q, &G.a[ai], f); fmt_price(pr, avg);
            if (f > 0) ui_msg(C_UP, "Closed %s %s @ %s%s", q, G.a[ai].tk, pr, f < fabsf(p) ? " (partial)" : "");
            else ui_msg(C_DN, "Could not close %s", G.a[ai].tk);
        }
    }
    else if (eq(c, "cancel")) {
        if (ntok < 2) { ui_msg(C_DN, "cancel ID | TICK | all"); return; }
        if (eq(tok[1], "all")) { ui_msg(C_DIM, "Cancelled %d orders", cancel_matching(0, -1)); return; }
        if (isdigit((unsigned char)tok[1][0])) {
            uint32_t id = (uint32_t)strtoul(tok[1], NULL, 10);
            Order *o = find_order(id);
            if (o && o->owner == 0) { cancel_order(id); ui_msg(C_DIM, "Cancelled #%lu", (unsigned long)id); }
            else ui_msg(C_DN, "No order #%lu", (unsigned long)id);
            return;
        }
        int ai = asset_arg(1); if (ai < 0) return;
        ui_msg(C_DIM, "Cancelled %d %s orders", cancel_matching(0, ai), G.a[ai].tk);
    }
    else if (eq(c, "amend")) {
        if (ntok < 2) { ui_msg(C_DN, "amend ID price P qty Q"); return; }
        Order *o = find_order((uint32_t)strtoul(tok[1], NULL, 10));
        if (!o || o->owner != 0) { ui_msg(C_DN, "No such order"); return; }
        Order n = *o;
        for (int i = 2; i + 1 < ntok; i += 2) {
            if (eq(tok[i], "price")) { if (n.type == OT_LIMIT) n.price = (float)atof(tok[i + 1]); else n.stop = (float)atof(tok[i + 1]); }
            else if (eq(tok[i], "qty")) n.qty = (float)atof(tok[i + 1]);
        }
        Order backup = *o;
        o->active = 0;
        char res[64];
        if (!place_order(&n, res, sizeof res)) { *o = backup; ui_msg(C_DN, "%s", res); }
        else ui_msg(C_UP, "Amended: %s", res);
    }
    else if (eq(c, "alert")) {
        /* alert TICK > P  |  alert TICK < P  |  alert clear */
        if (ntok > 1 && eq(tok[1], "clear")) { memset(G.alerts, 0, sizeof G.alerts); ui_msg(C_DIM, "Alerts cleared"); return; }
        int ai = asset_arg(1); if (ai < 0) return;
        if (ntok < 4) { ui_msg(C_DN, "alert TICK > price  or  < price"); return; }
        for (int k = 0; k < MAX_ALERTS; k++) if (!G.alerts[k].active) {
            G.alerts[k].active = 1; G.alerts[k].asset = ai;
            G.alerts[k].above = tok[2][0] == '>';
            G.alerts[k].price = (float)atof(tok[3]);
            ui_msg(C_UP, "Alert set: %s %s %s", G.a[ai].tk, G.alerts[k].above ? ">=" : "<=", tok[3]);
            return;
        }
        ui_msg(C_DN, "All %d alert slots in use", MAX_ALERTS);
    }
    else if (eq(c, "go") || eq(c, "goto")) { int ai = asset_arg(1); if (ai >= 0) ui_goto_asset(ai); }
    else if (eq(c, "watch")) {
        int ai = asset_arg(1); if (ai < 0) return;
        for (int j = 0; j < G.nwatch; j++) if (G.watch[j] == ai) { G.watch[j] = G.watch[--G.nwatch]; ui_msg(C_DIM, "Unwatched %s", G.a[ai].tk); return; }
        if (G.nwatch < MAX_WATCH) { G.watch[G.nwatch++] = ai; ui_msg(C_DIM, "Watching %s", G.a[ai].tk); }
    }
    else if (eq(c, "save")) {
        int s = ntok > 1 ? atoi(tok[1]) : CFG.quick_slot;
        if (s < 1 || s >= NUM_SAVE_SLOTS) { ui_msg(C_DN, "Slots 1-%d", NUM_SAVE_SLOTS - 1); return; }
        if (!plat_fs_ready()) { ui_msg(C_DN, "Can't write the save folder"); return; }
        int ok = ui_save(s);
        ui_msg(ok ? C_UP : C_DN, ok ? "Saved to %s" : "Save to %s failed", slot_file(s));
    }
    else if (eq(c, "load")) {
        int s = ntok > 1 ? atoi(tok[1]) : CFG.quick_slot;
        if (s < 0 || s >= NUM_SAVE_SLOTS) { ui_msg(C_DN, "Slots 0-%d", NUM_SAVE_SLOTS - 1); return; }
        cpu_boost(); int r = load_game(s);
        if (r > 0) { U.running = 0; ui_msg(r == 2 ? C_ORANGE : C_UP, r == 2 ? "Loaded %s (edited)" : "Loaded %s", slot_file(s)); }
        else ui_msg(C_DN, r < 0 ? "%s is not a PicoMarket save" : "%s is empty or missing", slot_file(s));
    }
    else if (eq(c, "speed")) {
        /* speed x1.5 | speed 3s (real seconds per game hour) | speed max (x100) | speed (list) */
        const char *t = ntok > 1 ? tok[1] : "";
        size_t L = strlen(t);
        double v = atof(t[0] == 'x' || t[0] == 'X' ? t + 1 : t);
        if (!L) { char b[16]; speed_label(b); ui_msg(C_DIM, "Speed %s. Try speed x1.5, speed 3s, speed max", b); }
        else if (eq(t, "max")) { U.custom_ms = 0; U.speed = NSPEED - 1; U.running = 1; }
        else if (L > 1 && (t[L - 1] == 's' || t[L - 1] == 'S') && v > 0) {
            if (v < 0.02) v = 0.02;   /* x100 */
            if (v > 600) v = 600;
            U.custom_ms = (uint32_t)(v * 1000 + 0.5); U.running = 1;
        }
        else if (v > 0) {
            if (v < 0.05) v = 0.05;
            if (v > 100) v = 100;
            int hit = -1;
            for (int i = 0; i < NSPEED; i++) if (fabs(atof(SPEED_TXT[i] + 1) - v) < 1e-6) hit = i;
            if (hit >= 0) { U.speed = hit; U.custom_ms = 0; }
            else U.custom_ms = (uint32_t)(2000 / v + 0.5);
            U.running = 1;
        }
        else ui_msg(C_DN, "speed x1.5, speed 3s or speed max");
    }
    else if (eq(c, "heat") || eq(c, "heatmap")) U.screen = SCR_HEAT;
    else if (eq(c, "fut") || eq(c, "futures") || eq(c, "fx")) {
        if (!CFG.f_futures) ui_msg(C_DN, "Futures & currencies are off in Settings");
        else U.screen = SCR_DERIV;
    }
    else if (eq(c, "goal")) U.screen = SCR_GOAL;
    else if (eq(c, "review")) { U.screen = SCR_PORT; U.port_an = 2; }
    else if (eq(c, "step")) {
        /* step 6 | step 6h | step 2d | step 1w   (trading hours; a day is 7, a week 5 days) */
        const char *t = ntok > 1 ? tok[1] : "1";
        int v = atoi(t); size_t L = strlen(t);
        char u = L ? t[L - 1] : 'h';
        if (v <= 0) v = 1;
        int h = u == 'd' || u == 'D' ? v * HOURS_PER_DAY : u == 'w' || u == 'W' ? v * 5 * HOURS_PER_DAY : v;
        if (h > HOURS_PER_DAY * DAYS_PER_YEAR) h = HOURS_PER_DAY * DAYS_PER_YEAR;
        U.running = 0; step_hours(h);
    }
    else if (eq(c, "new")) {
        NewGameOpts o = U.ng;
        o.seed = ntok > 1 ? (uint32_t)strtoul(tok[1], NULL, 10) : hash32(plat_ms());
        world_new(&o);
        U.running = 0; U.screen = SCR_MARKET;
        ui_msg(C_HI, "New world #%lu. " CLOCK_KEY " to start.", (unsigned long)o.seed);
    }
    else if (eq(c, "tour")) {
        CFG.tour = !CFG.tour; U.tour_step = 0; U.tour_saved = 0; settings_save();
        ui_msg(C_HI, CFG.tour ? "Tour on: follow the bar at the bottom" : "Tour off");
    }
    else if (eq(c, "bank") || eq(c, "banks")) {
        int bk = ntok > 1 ? bank_tok(tok[1], 1) : -1;
        if (bk >= 0) U.ksel = bk;
        U.screen = SCR_BANK;
    }
    else if (eq(c, "deposit") || eq(c, "dep") || eq(c, "withdraw") || eq(c, "wd")) {
        /* deposit AMT|all [BANK]   withdraw AMT|all [BANK]: no terms, no fees */
        int in = eq(c, "deposit") || eq(c, "dep");
        int bk = ntok > 2 ? bank_tok(tok[2], 1) : U.ksel;
        double v;
        if (ntok < 2 || bk < 0) { ui_msg(C_DIM, in ? "deposit AMT|all [BANK 1-8]" : "withdraw AMT|all [BANK 1-8]"); return; }
        if (eq(tok[1], "all")) v = in ? floor(free_cash(OWNER_PLAYER) * 100) / 100 : G.bk_dep[bk];
        else if (!money_arg(tok[1], &v)) { ui_msg(C_DN, "'%s' is not an amount", tok[1]); return; }
        char m[24];
        if (in) {
            EV.msg[0] = 0;
            if (bank_deposit(bk, v)) { fmt_money(m, v); ui_msg(C_UP, "Deposited %s at %.24s", m, bank_name(bk)); }
            else ui_msg(C_DN, "%s", EV.msg);
            EV.msg[0] = 0;
        } else {
            double got = bank_withdraw(bk, v); fmt_money(m, got);
            ui_msg(got > 0 ? C_UP : C_DN, got > 0 ? "Withdrew %s" : "Nothing on deposit there", m);
        }
        U.ksel = bk; U.screen = SCR_BANK;
    }
    else if (eq(c, "borrow")) {
        /* borrow AMT|max [TERM [monthly|yearly]] [@BANK]: no term = the credit line */
        if (ntok < 2) { ui_msg(C_DIM, "borrow AMT|max [TERM [monthly|yearly]] [@BANK]"); return; }
        double v; int mo = 0, pay = TP_END, bk = U.ksel;
        if (eq(tok[1], "max")) v = floor(borrow_room());
        else if (!money_arg(tok[1], &v)) { ui_msg(C_DN, "'%s' is not an amount", tok[1]); return; }
        for (int i = 2; i < ntok; i++) {
            const char *w = tok[i];
            if (eq(w, "monthly") || eq(w, "month")) pay = TP_MONTH;
            else if (eq(w, "yearly") || eq(w, "year") || eq(w, "annual")) pay = TP_YEAR;
            else if (eq(w, "end")) pay = TP_END;
            else if (bank_tok(w, 0) >= 0) bk = bank_tok(w, 0);
            else if (term_months(w) > 0) mo = term_months(w);
            else { ui_msg(C_DN, "Don't understand '%s' (term 1m-30y, monthly, yearly, @BANK)", w); return; }
        }
        if (pay != TP_END && !mo) { ui_msg(C_DN, "Payments need a term, e.g. borrow 5k 5y monthly"); return; }
        EV.msg[0] = 0;
        char m[24]; fmt_money(m, v);
        if (!mo) {
            if (bank_borrow(bk, v)) ui_msg(C_HI, "Borrowed %s from %.20s at %.2f%%", m, bank_name(bk), bank_line_rate(bk) * 100);
            else ui_msg(C_DN, "%s", EV.msg[0] ? EV.msg : "Nothing borrowed");
        } else {
            int k = bank_borrow_term(bk, v, mo, pay);
            if (k < 0) ui_msg(C_DN, "%s", EV.msg[0] ? EV.msg : "Nothing borrowed");
            else if (G.tl_pay[k] == TP_END) ui_msg(C_HI, "Borrowed %s for %d months at %.2f%%, due at the end", m, mo, G.tl_rate[k] * 100);
            else { char q[24]; fmt_money(q, tloan_payment(k)); ui_msg(C_HI, "Borrowed %s at %.2f%%: %s a %s", m, G.tl_rate[k] * 100, q, G.tl_pay[k] == TP_YEAR ? "year" : "month"); }
        }
        EV.msg[0] = 0;
        U.ksel = bk;
    }
    else if (eq(c, "repay")) {
        /* repay AMT|all [@BANK]: credit lines first, then the term loans that end soonest */
        int bk = -1; double v = bank_debt();
        for (int i = 2; i < ntok; i++) if (bank_tok(tok[i], 1) >= 0) bk = bank_tok(tok[i], 1);
        double owed = bk < 0 ? bank_debt() : bank_debt_at(bk);
        if (owed <= 0) { ui_msg(C_DIM, "No loan to repay"); return; }
        if (ntok < 2 || eq(tok[1], "all")) v = owed;
        else if (!money_arg(tok[1], &v)) { ui_msg(C_DN, "'%s' is not an amount", tok[1]); return; }
        double r = bank_repay(bk, v); char m[24]; fmt_money(m, r);
        ui_msg(r > 0 ? C_UP : C_DN, r > 0 ? "Repaid %s" : "No free cash to repay with", m);
    }
    else if (c[0] == '/') { admin_cmd(); }
    else if (eq(c, "admin")) ui_msg(C_DN, "Admin commands start with / now: /cash 1000, /help");
    else if (eq(c, "help") || eq(c, "?")) {
        const char *u = ntok > 1 ? cmd_usage(tok[1]) : NULL;
        if (u) ui_msg(C_HI, "%s", u);
        else help_open(3);
    }
    else ui_msg(C_DN, "Unknown command '%s' (try help)", c);
}
