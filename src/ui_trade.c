/* Order ticket and the command line. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include "ui.h"

enum { TF_SIDE, TF_TYPE, TF_QTY, TF_PRICE, TF_TIF, TF_SL, TF_TP, TF_SEND, NTF };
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
    float p = G.acc[0].pos[ai];
    if (side == SIDE_SELL && p > 0) { U.t.qty = p; t_preset = 4; }
    else if (side == SIDE_COVER && p < 0) { U.t.qty = -p; t_preset = 4; }
    else {
        /* about 10% of equity by default */
        float q = (float)(equity_of(0) * 0.10 / a->price);
        float mx = max_qty();
        if (q > mx) q = mx;
        U.t.qty = lot_round(a, q);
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
    float v = (float)atof(U.t_buf);
    const Asset *a = &G.a[U.t.asset];
    switch (U.t_field) {
        case TF_QTY: U.t.qty = lot_round(a, v); t_preset = -1; break;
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
    if (k == K_BS) {
        if (U.t_edit) { int n = (int)strlen(U.t_buf); if (n) U.t_buf[n - 1] = 0; }
        else if (U.t_field == TF_SL) U.t.sl = 0;
        else if (U.t_field == TF_TP) U.t.tp = 0;
        return 1;
    }
    if (k == K_DEL) { if (U.t_field == TF_SL) U.t.sl = 0; if (U.t_field == TF_TP) U.t.tp = 0; return 1; }
    if (k == K_UP) { commit_edit(); move_field(-1); return 1; }
    if (k == K_DOWN || k == K_TAB) { commit_edit(); move_field(1); return 1; }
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
            U.t.qty = lot_round(a, max_qty() * PRESETS[t_preset]);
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

void ticket_draw(void) {
    const Asset *a = &G.a[U.t.asset];
    int c0 = 3, r0 = 4, w = 47, h = 19;
    gfx_fill(c0 * CW - 2, ROWY(r0) - 3, w * CW + 6, h * CH + 6, C_DIM);
    gfx_fill(c0 * CW - 1, ROWY(r0) - 2, w * CW + 4, h * CH + 4, C_PANEL);
    int col = is_buy(U.t.side) ? C_UP : C_DN;
    char b1[24], b2[24], b3[24];
    gfx_rows(r0, 1, C_BG);
    gfx_fill(c0 * CW - 1, ROWY(r0), w * CW + 4, CH, col == C_UP ? C_UPBG : C_DNBG);
    gfx_textf(c0, r0, C_FG, -1, "%s %s  %s", U.t_amend ? "AMEND" : "ORDER", SIDE_NAME[U.t.side], a->tk);
    fmt_price(b1, bid_of(a)); fmt_price(b2, ask_of(a));
    gfx_textf(c0 + 22, r0, C_DIM, -1, "%s / %s", b1, b2);

    int row = r0 + 2;
    for (int f = 0; f < NTF; f++) {
        if (!field_visible(f)) continue;
        int sel = U.t_field == f;
        if (sel) gfx_fill(c0 * CW, ROWY(row), w * CW, CH, C_SEL);
        int bg = sel ? C_SEL : -1;
        const char *label = "";
        char val[48] = "";
        switch (f) {
            case TF_SIDE: label = "Side"; snprintf(val, sizeof val, "%s", SIDE_NAME[U.t.side]); break;
            case TF_TYPE: label = "Type"; snprintf(val, sizeof val, "%s", TYPE_NAME[U.t.type]); break;
            case TF_QTY: {
                label = "Quantity";
                fmt_qty(b1, a, U.t.qty);
                if (t_preset >= 0) snprintf(val, sizeof val, "%s (%d%% max)", b1, (int)(PRESETS[t_preset] * 100));
                else snprintf(val, sizeof val, "%s", b1);
                break;
            }
            case TF_PRICE:
                if (U.t.type == OT_TRAIL) { label = "Trail"; snprintf(val, sizeof val, "%.1f%%", U.t_trail_pct); }
                else if (U.t.type == OT_TWAP) { label = "Slices"; snprintf(val, sizeof val, "%d hours", U.t_slices); }
                else { label = U.t.type == OT_LIMIT ? "Limit price" : "Stop trigger"; fmt_price(val, *price_field()); }
                break;
            case TF_TIF: label = "Expires"; snprintf(val, sizeof val, "%s", U.t.gtc ? "GTC (until cancelled)" : "Day"); break;
            case TF_SL: label = "Stop-loss"; if (U.t.sl > 0) fmt_price(val, U.t.sl); else strcpy(val, "off"); break;
            case TF_TP: label = "Take-profit"; if (U.t.tp > 0) fmt_price(val, U.t.tp); else strcpy(val, "off"); break;
            case TF_SEND: label = ""; break;
        }
        if (f == TF_SEND) {
            gfx_textf(c0 + 14, row, col, bg, "[ SEND ORDER ]");
        } else {
            gfx_text(c0 + 1, row, label, C_DIM, bg);
            if (sel && U.t_edit) gfx_textf(c0 + 14, row, C_HI, bg, "%s_", U.t_buf);
            else gfx_textf(c0 + 14, row, C_FG, bg, "%s%s%s", f == TF_QTY || f == TF_SIDE || f == TF_TYPE || f == TF_TIF || f == TF_PRICE || f == TF_SL || f == TF_TP ? "< " : "", val, " >");
        }
        row++;
    }
    /* estimate */
    row = r0 + 11;
    gfx_fill(c0 * CW, ROWY(row) - 2, w * CW, 1, C_DARK);
    float q = U.t.qty;
    float avg = 0, touch = is_buy(U.t.side) ? ask_of(a) : bid_of(a);
    if (U.t.type == OT_MARKET || U.t.type == OT_TWAP) {
        float fq = estimate_fill(U.t.asset, U.t.side, U.t.type == OT_TWAP ? q / (U.t_slices ? U.t_slices : 1) : q, &avg);
        float slip = touch > 0 ? fabsf(avg / touch - 1) : 0;
        fmt_price(b1, avg);
        gfx_textf(c0 + 1, row, C_FG, -1, "Est. avg %s  slippage %.2f%%", b1, slip * 100);
        if (U.t.type == OT_MARKET && fq < q * 0.999f) { fmt_qty(b2, a, fq); gfx_textf(c0 + 1, row + 1, C_ORANGE, -1, "Book depth: only ~%s fills within 6%%", b2); row++; }
    } else if (U.t.type == OT_LIMIT) { avg = U.t.price; gfx_textf(c0 + 1, row, C_FG, -1, "Rests in the book until the price trades"); }
    else { avg = U.t.type == OT_STOP ? U.t.stop : a->price; gfx_textf(c0 + 1, row, C_FG, -1, "Becomes a market order when triggered"); }
    row++;
    double notional = (double)q * (avg > 0 ? avg : a->price);
    double fee = player_fee(a, notional);
    fmt_money(b1, notional); fmt_money(b2, fee);
    gfx_textf(c0 + 1, row++, C_FG, -1, "Value %s  fee %s", b1, b2);
    fmt_money(b3, free_cash(0));
    fmt_qty(b1, a, max_qty());
    gfx_textf(c0 + 1, row++, C_DIM, -1, "Free cash %s  max %s", b3, b1);
    float pos = G.acc[0].pos[U.t.asset];
    if (pos) { fmt_qty(b1, a, pos); gfx_textf(c0 + 1, row++, C_DIM, -1, "You hold %s", b1); }
    gfx_textf(c0 + 1, r0 + h - 1, C_DIM, -1, "Up/Dn field  </> change  0-9 type  Ent send");
}

/* ================= command line ================= */
void cmd_draw(void) {
    gfx_rows(25, 1, C_SEL);
    gfx_textf(0, 25, C_HI, -1, ":%s_", U.cmd);
}

int cmd_key(int k) {
    if (k == K_ESC) { U.cmd_on = 0; return 1; }
    if (k == K_ENTER) {
        U.cmd_on = 0;
        char line[64]; strcpy(line, U.cmd);
        run_command(line);
        return 1;
    }
    if (k == K_BS) { if (U.cmd_len) U.cmd[--U.cmd_len] = 0; else U.cmd_on = 0; return 1; }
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

static void trade_cmd(int side) {
    /* side TICK qty|$amt|all [@ price] [gtc] [stop P] [trail N] [twap N] [sl P] [tp P] */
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
    else if (qs[0] == '$') { dollars = 1; qv = (float)atof(qs + 1); }
    else qv = (float)atof(qs);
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
        float p = G.acc[0].pos[ai];
        if (side == SIDE_SELL) qv = p > 0 ? p : 0;
        else if (side == SIDE_COVER) qv = p < 0 ? -p : 0;
        else qv = max_affordable(0, ai, side);
    } else if (dollars) qv = px_ref > 0 ? qv / px_ref : 0;
    o.qty = lot_round(a, qv);
    char res[64];
    uint32_t id = place_order(&o, res, sizeof res);
    ui_msg(id ? C_UP : C_DN, "%s", res);
}

static const char *ADMIN_HELP =
    "admin cash N | price TK P | news TK|sector|market|crypto PCT | pump/dump TK PCT | earnings TK | bankrupt TK | nomargin | freetrade | reveal";

static void admin_cmd(void) {
    if (ntok < 2 || eq(tok[1], "help")) {
        ui_msg(C_MAG, "cash N, price TK P, news X PCT, pump TK P");
        add_news(255, 0, "%.59s", ADMIN_HELP);
        add_news(255, 0, "%.59s", ADMIN_HELP + 59);
        return;
    }
    G.cheated = 1;
    if (eq(tok[1], "cash") && ntok > 2) { G.acc[0].cash += atof(tok[2]); ui_msg(C_MAG, "Cash adjusted"); return; }
    if (eq(tok[1], "nomargin")) { G.nomargin = !G.nomargin; ui_msg(C_MAG, "Margin calls %s", G.nomargin ? "OFF" : "ON"); return; }
    if (eq(tok[1], "freetrade")) { G.freetrade = !G.freetrade; ui_msg(C_MAG, "Commission %s", G.freetrade ? "OFF" : "ON"); return; }
    if (eq(tok[1], "reveal")) { G.reveal = !G.reveal; ui_msg(C_MAG, "Fair values %s", G.reveal ? "shown" : "hidden"); return; }
    if (eq(tok[1], "price") && ntok > 3) {
        int ai = asset_arg(2); if (ai < 0) return;
        Asset *a = &G.a[ai];
        if (a->stable) { ui_msg(C_DN, "A stablecoin's peg can't be repriced"); return; }
        float p = (float)atof(tok[3]);
        if (p <= 0) { ui_msg(C_DN, "Price must be positive"); return; }
        a->mid = p; a->price = tick_round(a, p);
        if (a->price > a->hi) a->hi = a->price;
        if (a->price < a->lo) a->lo = a->price;
        ui_msg(C_MAG, "%s set to %s", a->tk, tok[3]);
        return;
    }
    if (eq(tok[1], "bankrupt") && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        if (G.a[ai].crypto) { ui_msg(C_DN, "Only stocks can go bankrupt"); return; }
        force_bankrupt(ai);
        ui_msg(C_MAG, "%s is bankrupt", G.a[ai].tk);
        return;
    }
    if ((eq(tok[1], "pump") || eq(tok[1], "dump")) && ntok > 2) {
        int ai = asset_arg(2); if (ai < 0) return;
        float pct = ntok > 3 ? (float)atof(tok[3]) : 25;
        force_pump(ai, eq(tok[1], "pump") ? pct : -fabsf(pct));
        return;
    }
    if (eq(tok[1], "earnings") && ntok > 2) { int ai = asset_arg(2); if (ai >= 0) force_earnings(ai); return; }
    if (eq(tok[1], "news") && ntok > 3) {
        float pct = (float)atof(tok[3]);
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
    ui_msg(C_DN, "Unknown admin command (admin help)");
}

void run_command(const char *line_in) {
    static char line[64];
    strncpy(line, line_in, sizeof line - 1);
    line[sizeof line - 1] = 0;
    ntok = 0;
    for (char *p = strtok(line, " "); p && ntok < 16; p = strtok(NULL, " ")) tok[ntok++] = p;
    if (!ntok) return;
    const char *c = tok[0];
    if (eq(c, "buy") || eq(c, "b")) trade_cmd(SIDE_BUY);
    else if (eq(c, "sell") || eq(c, "s")) trade_cmd(SIDE_SELL);
    else if (eq(c, "short")) trade_cmd(SIDE_SHORT);
    else if (eq(c, "cover")) trade_cmd(SIDE_COVER);
    else if (eq(c, "close")) {
        if (ntok > 1 && eq(tok[1], "all")) {
            int n = 0;
            for (int i = 0; i < G.nassets; i++) {
                float p = G.acc[0].pos[i], avg;
                if (!p) continue;
                cancel_matching(0, i);
                if (execute(0, i, p > 0 ? SIDE_SELL : SIDE_COVER, fabsf(p), 0, &avg) > 0) n++;
            }
            ui_msg(C_UP, "Closed %d positions", n);
        } else {
            int ai = asset_arg(1); if (ai < 0) return;
            float p = G.acc[0].pos[ai], avg;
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
        if (!plat_fs_ready()) { ui_msg(C_DN, "No SD card: insert one to save"); return; }
        int ok = ui_save(s);
        ui_msg(ok ? C_UP : C_DN, ok ? "Saved to %s" : "Save to %s failed", slot_file(s));
    }
    else if (eq(c, "load")) {
        int s = ntok > 1 ? atoi(tok[1]) : CFG.quick_slot;
        if (s < 0 || s >= NUM_SAVE_SLOTS) { ui_msg(C_DN, "Slots 0-%d", NUM_SAVE_SLOTS - 1); return; }
        int r = load_game(s);
        if (r > 0) { U.running = 0; ui_msg(r == 2 ? C_ORANGE : C_UP, r == 2 ? "Loaded %s (edited)" : "Loaded %s", slot_file(s)); }
        else ui_msg(C_DN, r < 0 ? "%s is not a PicoMarket save" : "%s is empty or no SD card", slot_file(s));
    }
    else if (eq(c, "speed")) {
        int s = ntok > 1 ? atoi(tok[1]) : 2;
        if (s < 1) s = 1;
        if (s > 6) s = 6;
        U.speed = s - 1; U.running = 1;
    }
    else if (eq(c, "new")) {
        NewGameOpts o = U.ng;
        o.seed = ntok > 1 ? (uint32_t)strtoul(tok[1], NULL, 10) : hash32(plat_ms());
        world_new(&o);
        U.running = 0; U.screen = SCR_MARKET;
        ui_msg(C_HI, "New world #%lu. Space to start.", (unsigned long)o.seed);
    }
    else if (eq(c, "admin")) admin_cmd();
    else if (eq(c, "help") || eq(c, "?")) { U.screen = SCR_HELP; U.hpage = 3; }
    else ui_msg(C_DN, "Unknown command '%s' (try help)", c);
}
