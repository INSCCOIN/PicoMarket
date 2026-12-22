#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../../../../src/ui.h"
#include "api.h"

int  setx_row(int i, const char **label, char *val);
void setx_step(int i, int d);
int  scx_count(void); void scx_open(const Custom *c, int is_file);
int  scx_row(int f, const char **label, char *val, int len, const char **hint);
void scx_step(int f, int d); const Custom *scx_def(void); int scx_save(void);
int  adx_groups(void); const char *adx_group(int g, int *n); const char *adx_cmd(int g, int i);
void adx_pick(int g, int i); int adx_arg(int f, char *label, int len, const char **val);
void adx_step(int f, int d); void adx_run(void);

/* ---------- JSON ---------- */
static char *jb; static int jn_, jcap;
static void raw(const char *s, int l) {
    if (jn_ + l + 1 > jcap) { jcap = (jn_ + l + 1) * 2 + 4096; jb = realloc(jb, (size_t)jcap); }
    memcpy(jb + jn_, s, (size_t)l); jn_ += l; jb[jn_] = 0;
}
static void sep(void) { if (jn_ && !strchr("[{:,", jb[jn_ - 1])) raw(",", 1); }
static void open_(char c) { sep(); raw(&c, 1); }
static void close_(char c) { raw(&c, 1); }
static void S(const char *s) {
    sep(); raw("\"", 1);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        static const char *const CURS[] = { "\u20ac", "\u00a3", "\u00a5", "\u20b9", "\u20bf", "\u20a9" };   /* the game font's own codes */
        if (c >= 0x80 && c <= 0x85) raw(CURS[c - 0x80], (int)strlen(CURS[c - 0x80]));
        else if (c == '"' || c == '\\') { raw("\\", 1); raw(s, 1); }
        else if (c < 32) raw(" ", 1);
        else if (c < 127) raw(s, 1);
        else raw("?", 1);
    }
    raw("\"", 1);
}
static void F(const char *fmt, ...) { char b[256]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); S(b); }
static void N(double v) { char b[40]; if (!isfinite(v)) v = 0; sep(); raw(b, snprintf(b, sizeof b, "%.8g", v)); }
static void K(const char *k) { S(k); raw(":", 1); }
static void KN(const char *k, double v) { K(k); N(v); }
static void KS(const char *k, const char *v) { K(k); S(v); }
static void KM(const char *k, double v) { char b[32]; fmt_money(b, v); KS(k, b); }
static const char *price_s(float v) { static char b[32]; if (v == 0) return "0.00"; fmt_price(b, v); return b; }
static void KP(const char *k, float v) { KS(k, price_s(v)); }
static void M(double v) { char b[32]; fmt_money(b, v); S(b); }
static void P(float v) { S(price_s(v)); }
#define OBJ(k) do { K(k); open_('{'); } while (0)
#define ARR(k) do { K(k); open_('['); } while (0)
#define PAIR(l, ...) do { open_('['); S(l); F(__VA_ARGS__); close_(']'); } while (0)
static void pair_m(const char *l, double v) { open_('['); S(l); M(v); close_(']'); }

static const char *date_s(int day, int hour) { static char b[32]; fmt_date(b, day, hour); return b; }
static int kind_of(const Asset *a) { return a->crypto ? 1 : a->bond ? 2 : a->etf ? 3 : 0; }
static float day_chg(const Asset *a) { return a->prev_close > 0 ? a->price / a->prev_close - 1 : 0; }
static int okai(int i) { return i >= 0 && i < G.nassets; }

/* ---------- messages ---------- */
static int msg_seq, msg_kind; static char msg_txt[80];
static void take_msgs(void) {
    if (EV.msg[0]) { snprintf(msg_txt, sizeof msg_txt, "%s", EV.msg); msg_kind = (EV.flags & EV_PAUSE) ? 3 : 0; msg_seq++; EV.msg[0] = 0; }
    if (EV.flags & EV_PAUSE) { if (CFG.autopause) U.running = 0; }
    EV.flags = 0;
    if (U.msg[0]) {
        snprintf(msg_txt, sizeof msg_txt, "%s", U.msg);
        msg_kind = U.msg_col == C_UP ? 1 : U.msg_col == C_DN ? 2 : U.msg_col == C_ORANGE ? 3 : 0;
        msg_seq++; U.msg[0] = 0;
    }
}

/* ---------- the clock ---------- */
void api_init(void) { ui_init(); records_load(); U.have_game = 0; CFG.tour = 0; }
int api_tick(void) {
    uint32_t now = plat_ms();
    int moved = 0, seq = msg_seq;
    if (U.have_game && U.running) {
        uint32_t iv = speed_ms();
        if ((int32_t)(now - U.next_tick) >= 0) {
            int n = iv ? 1 + (int)((now - U.next_tick) / iv) : 4;
            if (n > 6) n = 6;
            for (int i = 0; i < n && U.running; i++) {
                int day = G.day, every = AUTOSAVE_DAYS[CFG.autosave];
                sim_tick(); take_msgs(); moved = 1;
                if (every && G.day != day && G.day % every == 0) { save_game(0); journal_flush(); }
            }
            U.next_tick = (iv && (int32_t)(now - U.next_tick) < (int32_t)iv) ? U.next_tick + iv : now + iv;
        }
    }
    if (U.have_game && G.scn.kind && G.scn.state != SS_RUNNING && !G.scn.seen) U.running = 0;
    take_msgs();
    return moved || seq != msg_seq;
}
int api_rest(void) {
    if (!U.have_game || !U.running) return 1000;
    int32_t d = (int32_t)(U.next_tick - plat_ms());
    return d < 1 ? 1 : d > 50 ? 50 : d;
}
static int touched(void) { return G.day > 0 || G.hour > 0 || G.acc[0].trades > 0; }
void api_leave(void) {
    if (U.have_game && touched()) { save_game(0); journal_flush(); }
    settings_save();
}

/* ---------- queries ---------- */
static void goal_json(void) {
    char b[160];
    scn_title(b, sizeof b); KS("title", b);
    scn_goal_text(b, sizeof b); KS("goal", b);
    scn_restr_text(b, sizeof b); KS("rules", b);
    int p = scn_progress(b, sizeof b); KS("prog", b); KN("track", p);
    KN("state", G.scn.state); KN("seen", G.scn.seen); KN("why", G.scn.why); KN("ranked", !G.cheated);
    KN("left", G.scn.start_day + G.scn.days - G.day); KN("days", G.scn.days);
    KN("ret", G.start_cash > 0 ? equity_of(0) / G.start_cash - 1 : 0);
}
static void q_top(void) {
    KN("g", U.have_game); KS("cur", CUR); KN("run", U.running); KN("si", U.speed); KS("spd", SPEED_TXT[U.speed]);
    ARR("spds"); for (int i = 0; i < NSPEED; i++) S(SPEED_TXT[i]); close_(']');
    ARR("th"); for (int i = 0; i < 16; i++) N(PALETTE[i]); close_(']');
    ARR("msg"); N(msg_seq); N(msg_kind); S(msg_txt); close_(']');
    KN("short", CFG.f_short); KN("adv", CFG.f_advorders); KN("fut", CFG.f_futures); KN("opts", CFG.f_options);
    KN("crypto", CFG.f_crypto); KN("bonds", CFG.f_bonds); KN("etfs", CFG.f_etfs); KN("lead", CFG.f_leaders);
    if (!U.have_game) return;
    double eq = equity_of(0), d = eq - G.acc[0].eq_prev;
    KN("day", G.day); KN("hr", G.hour); KS("date", date_s(G.day, G.hour));
    KM("eq", eq); KM("dpl", fabs(d)); KN("dp", G.acc[0].eq_prev > 0 ? d / G.acc[0].eq_prev : 0);
    KN("ret", eq / G.start_cash - 1); KM("cash", G.acc[0].cash); KM("free", free_cash(0));
    KN("cheat", G.cheated);
    if (G.scn.kind) { OBJ("goal"); goal_json(); close_('}'); }
}
static void spark_json(int i, int n) {
    int have = bars_available(i); if (have < n) n = have;
    open_('[');
    for (int k = n; k > 0; k--) N(bar_close(&G.a[i], (G.hist_pos - k + HIST * 2) % HIST));
    N(G.a[i].price); close_(']');
}
static void q_market(int filter, int sort, int rev) {
    static int list[MAX_ASSETS];
    U.filter = filter; U.sort = sort; U.sort_rev = rev;
    int n = visible_assets(list);
    double si = G.idx_base > 0 ? 1000.0 * index_value(0) / G.idx_base : 0;
    float ip = G.hist_n ? (float)(si / G.idx_hist[(G.hist_pos - 1 + HIST) % HIST] - 1) : 0;
    KN("px", si); KN("pc", ip);
    ARR("rows");
    for (int r = 0; r < n; r++) {
        int i = list[r]; const Asset *a = &G.a[i];
        open_('['); N(i); S(a->tk); S(a->name); N(kind_of(a)); P(a->price); N(day_chg(a));
        if (G.ppos[i]) { char q[24]; fmt_qty(q, a, (float)G.ppos[i]); S(q); } else S("");
        N(a->halted ? 1 : a->distress ? 2 : 0);
        if (n <= 400) spark_json(i, 24); else { open_('['); close_(']'); }
        close_(']');
    }
    close_(']');
}
static void q_heat(int filter) {
    static int list[MAX_ASSETS];
    U.filter = filter; U.sort = SORT_LIST; U.sort_rev = 0;
    int n = visible_assets(list);
    ARR("rows");
    for (int r = 0; r < n; r++) {
        int i = list[r]; const Asset *a = &G.a[i];
        if (a->stable || a->etf) continue;
        double cap = a->bond ? 1 : (double)a->price * (a->crypto ? a->supply : a->shares);
        open_('['); N(i); S(a->tk); N(day_chg(a)); N(cap); S(a->crypto ? "Crypto" : a->bond ? "Bonds" : sector_name(a->sector)); N(G.ppos[i] != 0); close_(']');
    }
    close_(']');
}
static void news_json(int ai, int max) {
    ARR("news"); int n = 0;
    for (int k = 0; k < G.news_n && n < max; k++) {
        const News *e = &G.news[(G.news_head - 1 - k + MAX_NEWS * 2) % MAX_NEWS];
        if (ai >= 0 && e->asset != ai) continue;
        if (!CFG.f_crypto && e->asset < G.nassets && G.a[e->asset].crypto) continue;
        open_('['); S(date_s(e->day, -1)); N(e->tone); S(e->text);
        if (e->asset < G.nassets) { N(e->asset); S(G.a[e->asset].tk); } else { N(-1); S(""); }
        N(G.day - e->day); close_(']'); n++;
    }
    close_(']');
}
static void stats_json(int ai) {
    const Asset *a = &G.a[ai];
    ARR("stats");
    if (a->etf) {
        int n = 0; for (int i = 0; i < G.nstocks; i++) n += etf_holds(a, &G.a[i]);
        PAIR("Tracks", "%s", a->etf_sec == 255 ? "Every stock" : sector_name(a->etf_sec)); PAIR("Companies", "%d", n);
    } else if (a->bond) {
        PAIR("Yield", "%.2f%%", bond_yield(a) * 100); PAIR("Duration", "%.1f yrs", bond_duration(a));
        PAIR("Policy rate", "%.2f%%", G.m.rate * 100); PAIR("10y minus 2y", "%+.2f%%", (G.m.y10 - G.m.y2) * 100);
    } else if (!a->crypto) {
        float ttm = a->last_eps * 4;
        pair_m("Market cap", (double)a->price * a->shares * 1e6);
        if (ttm > 0) PAIR("P/E", "%.1f", a->price / ttm); else PAIR("P/E", "Loss");
        PAIR("Last EPS", "%.2f", a->last_eps); PAIR("Next EPS est.", "%.2f", a->est_eps);
        pair_m("Revenue", a->revenue * 1e6); PAIR("Growth", "%+.0f%%", a->growth * 100);
        PAIR("Margin", "%.1f%%", a->margin * 100); pair_m("Debt", a->debt * 1e6);
        PAIR("Dividend yield", "%.1f%%", a->payout > 0 && a->last_eps > 0 ? ttm * a->payout / a->price * 100 : 0.0);
        int nd = (EARN_PERIOD - (G.day + a->earn_off) % EARN_PERIOD) % EARN_PERIOD;
        if (CFG.f_earnings) { if (nd) PAIR("Reports in", "%d day%s", nd, nd == 1 ? "" : "s"); else PAIR("Reports", "Today"); }
    } else {
        pair_m("Market cap", (double)a->price * a->supply * 1e6);
        PAIR("Supply", "%.1fM", a->supply); PAIR("New supply", "%.1f%%/yr", a->inflation * 100);
        PAIR("Adoption", "%+.0f%%", a->growth * 100); PAIR("Crypto cycle", "%s", G.m.c_bull ? "Bull" : "Bear");
        if (a->stable) PAIR("Peg", "%+.1f%%", a->peg * 100);
        if (a->unlock_day >= G.day) PAIR("Unlock in", "%dd, %d%%", a->unlock_day - G.day, a->unlock_pct);
    }
    PAIR("Beta", "%.2f", a->beta); PAIR("Volatility", "%.0f%%", a->vol * 100);
    double base = (a->crypto ? a->supply : a->shares) * 1e6;
    if (!is_fund(a) && base > 0) PAIR("Sold short", "%.2f%%", a->short_int / base * 100);
    { char q[24]; fmt_qty(q, a, a->vol_today); PAIR("Volume today", "%s", q); }
    if (G.reveal) { char p[24]; fmt_price(p, a->fair); PAIR("Fair value", "%s", p); }
    close_(']');
}
static void q_asset(int i) {
    if (!okai(i)) return;
    U.cur = i;
    const Asset *a = &G.a[i]; char b[32];
    KN("i", i); KS("tk", a->tk); KS("name", a->name); KN("kind", kind_of(a));
    KS("sec", a->etf ? "Index fund" : a->bond ? "Bond fund" : sector_name(a->sector));
    KN("gone", a->delisted); KN("halt", a->halted); KN("dist", a->distress);
    KP("ps", a->price); KN("p", a->price); KN("dc", day_chg(a)); KP("dd", fabsf(a->price - a->prev_close));
    KP("bid", bid_of(a)); KP("ask", ask_of(a)); KP("o", a->open); KP("h", a->hi); KP("l", a->lo);
    int w = 0; for (int k = 0; k < G.nwatch; k++) w |= G.watch[k] == i;
    KN("watch", w); KN("opt", CFG.f_options && is_stock(a));
    double pos = G.ppos[i];
    KN("pos", pos);
    if (pos) {
        double pnl = (a->price - G.pavg[i]) * pos;
        fmt_qty(b, a, (float)fabs(pos)); KS("posq", b); KP("avg", G.pavg[i]); KM("val", fabs(pos * a->price));
        KM("pnl", fabs(pnl)); KN("pnlv", pnl);
        KN("pp", G.pavg[i] > 0 ? (a->price / G.pavg[i] - 1) * (pos > 0 ? 1 : -1) : 0);
    }
    stats_json(i);
    ARR("book");
    for (int s = 0; s < 2; s++) {           /* the market maker's levels plus every resting order in them */
        int asks = !s;
        float L = lvl_size(a), st = lvl_step(a), touch = asks ? ask_of(a) : bid_of(a);
        float tick = tick_round(a, touch * 1.0001f) - tick_round(a, touch); if (tick <= 0) tick = touch * 0.0001f;
        if (!a->crypto) tick = fmaxf(tick, touch >= 1 ? 0.01f : 0.0001f);   /* a cent apart, or levels look the same */
        float inc = touch * st; if (inc < tick) inc = tick;
        float per = L * inc / (touch * st);
        for (int k = 0; k < 4; k++) {
            float px = asks ? touch + inc * k : touch - inc * k, sz = a->stable ? a->adv / 50 : per, mine = 0;
            float lo = asks ? px : px - inc, hi = asks ? px + inc : px;
            for (int q = 0; q < MAX_ORDERS; q++) {
                const Order *o = &G.ord[q];
                if (!o->active || o->asset != i || o->type != OT_LIMIT || (o->side == SIDE_BUY || o->side == SIDE_COVER) == asks) continue;
                if (o->price >= lo && o->price < hi) { sz += o->qty; if (o->owner == 0) mine += o->qty; }
            }
            open_('['); N(s); P(tick_round(a, px)); fmt_qty(b, a, sz); S(b); N(sz); N(mine > 0); close_(']');
        }
    }
    close_(']');
    ARR("alerts");
    for (int k = 0; k < MAX_ALERTS; k++) if (G.alerts[k].active && G.alerts[k].asset == i) { open_('['); N(k); N(G.alerts[k].above); P(G.alerts[k].price); close_(']'); }
    close_(']');
    news_json(i, 8);
}
static void q_bars(int i, int days) {
    if (!okai(i)) return;
    int n = days + 1, have = bars_available(i) + 1; if (n > have) n = have;
    const Asset *a = &G.a[i];
    ARR("b");
    for (int k = 0; k < n; k++) {
        float o, h, l, c; bar_at(i, k, n, &o, &h, &l, &c);
        int back = n - 1 - k;
        open_('['); N(o); N(h); N(l); N(c); N(back ? bar_vol(a, (G.hist_pos - back + HIST * 4) % HIST) : a->vol_today);
        S(back ? date_s(G.day - back, -1) : "Today"); P(c); close_(']');
    }
    close_(']');
    ARR("marks");                       /* the player's own trades in view */
    for (int k = 0; k < G.mylog_n; k++) {
        const LogEntry *e = &G.mylog[(G.mylog_head - 1 - k + MAX_MYLOG * 2) % MAX_MYLOG];
        if (e->kind != 0 || e->asset != i || G.day - e->day >= n) continue;
        open_('['); N(n - 1 - (G.day - e->day)); N(e->side == SIDE_BUY || e->side == SIDE_COVER); N(e->price); close_(']');
    }
    close_(']');
    if (G.ppos[i]) KN("avg", G.pavg[i]);
}
/* what an order would do: limits, a price to start from, and the estimate */
static void q_est(int i, int side, int type, double qty, double price, int slices) {
    if (!okai(i)) return;
    const Asset *a = &G.a[i]; char b[32];
    int buy = side == SIDE_BUY || side == SIDE_COVER;
    float mx = max_affordable(0, i, side);
    double held = G.ppos[i];
    if (side == SIDE_SELL) mx = held > 0 ? (float)held : 0;
    if (side == SIDE_COVER) mx = held < 0 ? (float)-held : 0;
    float q = qty_round(0, i, side, (float)qty);
    KN("max", mx); fmt_qty(b, a, mx); KS("maxs", b); KN("q", q); fmt_qty(b, a, q); KS("qs", b);
    KN("lot", a->crypto ? 0 : 1); KN("p", a->price); KP("ps", a->price); KP("bid", bid_of(a)); KP("ask", ask_of(a)); KN("dc", day_chg(a));
    double px = price > 0 ? tick_round(a, (float)price) : 0;
    KN("px", px); KP("pxs", (float)px);
    float avg = 0; float fill = q;
    if (type == OT_MARKET || type == OT_TWAP) fill = estimate_fill(i, side, type == OT_TWAP && slices > 0 ? q / slices : q, &avg);
    else avg = (type == OT_TRAIL ? a->price : (float)px);
    float ref = buy ? ask_of(a) : bid_of(a);
    double notional = (double)q * (avg > 0 ? avg : a->price), fee = player_fee(a, notional), fc = free_cash(0);
    double after = side == SIDE_BUY || side == SIDE_COVER ? fc - notional - fee : side == SIDE_SHORT ? fc - notional * 0.5 - fee : fc + notional - fee;
    KP("avg", avg); KN("slip", type == OT_MARKET && ref > 0 && avg > 0 ? fabsf(avg / ref - 1) : 0);
    KM("val", notional); KM("fee", fee); KM("after", after); KN("bad", after < 0);
    KN("thin", type == OT_MARKET && fill < q * 0.999f); fmt_qty(b, a, fill); KS("fills", b);
    if (side == SIDE_SELL || side == SIDE_COVER) {
        double pnl = (avg - G.pavg[i]) * (double)q * (side == SIDE_SELL ? 1 : -1) - fee;
        KM("pnl", fabs(pnl)); KN("pnlv", pnl);
    }
    const char *no = a->crypto ? scn_forbids(R_CRYPTO) : NULL;
    if (!no && side == SIDE_SHORT) no = scn_forbids(R_SHORT);
    if (a->halted) no = "Trading is halted";
    if (no) KS("no", no);
}
static void q_port(int days) {
    double eq = equity_of(0), lv = long_value(0), sv = short_value(0), cash = G.acc[0].cash;
    KM("eq", eq); KN("eqv", eq); KM("cash", cash); KM("free", free_cash(0)); KM("long", lv); KM("short", fabs(sv));
    KN("cashv", cash); KN("longv", lv); KN("shortv", fabs(sv)); KN("bankv", bank_net()); KM("bank", bank_net());
    double d = eq - G.acc[0].eq_prev, t = eq - G.start_cash;
    KM("dpl", fabs(d)); KN("dplv", d); KN("dp", G.acc[0].eq_prev > 0 ? d / G.acc[0].eq_prev : 0);
    KM("tpl", fabs(t)); KN("tplv", t); KN("ret", eq / G.start_cash - 1); KN("real", eq / G.start_cash / price_level() - 1);
    KM("realized", G.acc[0].realized); KM("fees", G.acc[0].fees); KM("tax", G.tax_paid); KM("taxdue", tax_due());
    int n = G.hist_n < days ? G.hist_n : days;
    ARR("h"); for (int k = n; k > 0; k--) N(G.eq_hist[(G.hist_pos - k + HIST * 2) % HIST]); N(eq); close_(']');
    ARR("pos");
    for (int i = 0; i < G.nassets; i++) if (G.ppos[i]) {
        const Asset *a = &G.a[i]; char q[24]; double pnl = (a->price - G.pavg[i]) * G.ppos[i];
        fmt_qty(q, a, (float)fabs(G.ppos[i]));
        open_('['); N(i); S(a->tk); S(a->name); N(kind_of(a)); S(q); N(G.ppos[i] > 0 ? 1 : -1); M(fabs(G.ppos[i] * a->price)); M(fabs(pnl)); N(pnl);
        N(G.pavg[i] > 0 ? (a->price / G.pavg[i] - 1) * (G.ppos[i] > 0 ? 1 : -1) : 0); N(fabs(G.ppos[i] * a->price)); N(day_chg(a)); close_(']');
    }
    close_(']');
    ARR("opts");
    for (int k = 0; k < MAX_OPTS; k++) if (G.opt[k].active) {
        const OptPos *o = &G.opt[k]; float bid = opt_bid(o->asset, o->call, o->strike, o->expiry);
        open_('['); N(k); S(G.a[o->asset].tk); N(o->call); P(o->strike); N(o->expiry - G.day); N(o->qty); P(o->cost); P(bid);
        double pnl = (bid - o->cost) * o->qty * OPT_MULT; M(fabs(pnl)); N(pnl); M(bid * o->qty * OPT_MULT); N(o->asset); close_(']');
    }
    close_(']');
    ARR("drv");
    for (int k = 0; k < NUM_DRV; k++) if (G.d[k].qty) {
        double pnl = drv_pnl(k, G.d[k].qty, G.d[k].avg, drv_price(k));
        open_('['); N(k); S(DRV_TK[k]); N(G.d[k].qty); M(fabs(pnl)); N(pnl); close_(']');
    }
    close_(']');
}
static void q_orders(void) {
    static const char *const T[] = { "Market", "Limit", "Stop", "Trailing stop", "Split" }, *const SD[] = { "Buy", "Sell", "Short", "Cover" };
    ARR("rows");
    for (int k = 0; k < MAX_ORDERS; k++) {
        const Order *o = &G.ord[k]; if (!o->active || o->owner != 0) continue;
        const Asset *a = &G.a[o->asset]; char q[24], p[24]; fmt_qty(q, a, o->qty); fmt_price(p, o->type == OT_LIMIT ? o->price : o->stop);
        open_('['); N(o->id); S(a->tk); S(SD[o->side]); S(T[o->type]); S(q);
        if (o->type == OT_TRAIL) F("%.1f%%, now %s", o->trail * 100, p); else if (o->type == OT_TWAP) F("%d hours left", o->twap_left); else S(p);
        S(o->gtc || o->type == OT_STOP || o->type == OT_TRAIL ? "Until cancelled" : "Today");
        N(o->asset); N(o->side); N(o->type); N(o->qty); N(o->type == OT_LIMIT ? o->price : o->stop); N(o->gtc); N(o->oco != 0); close_(']');
    }
    close_(']');
    ARR("alerts");
    for (int k = 0; k < MAX_ALERTS; k++) if (G.alerts[k].active) { open_('['); N(k); S(G.a[G.alerts[k].asset].tk); N(G.alerts[k].above); P(G.alerts[k].price); N(G.alerts[k].asset); close_(']'); }
    close_(']');
}
static void q_log(void) {
    static const char *const SD[] = { "Bought", "Sold", "Shorted", "Covered" };
    ARR("rows");
    for (int k = 0; k < G.mylog_n; k++) {
        const LogEntry *e = &G.mylog[(G.mylog_head - 1 - k + MAX_MYLOG * 2) % MAX_MYLOG];
        char t[80], q[24], p[24]; const char *tk = e->asset < G.nassets ? G.a[e->asset].tk : "";
        int drv = e->kind == 8; if (drv && e->asset < NUM_DRV) tk = DRV_TK[e->asset];
        fmt_price(p, e->price); if (!drv && e->asset < G.nassets) fmt_qty(q, &G.a[e->asset], e->qty); else snprintf(q, sizeof q, "%g", e->qty);
        switch (e->kind) {
            case 0: case 8: snprintf(t, sizeof t, "%s %s %s at %s", SD[e->side & 3], q, tk, p); break;
            case 1: snprintf(t, sizeof t, "%s paid out", tk); break;
            case 3: snprintf(t, sizeof t, "Margin call: %s %s", tk, q); break;
            case 4: snprintf(t, sizeof t, e->price > 0 ? "%s bought out at %s" : "%s went bankrupt", tk, p); break;
            case 5: snprintf(t, sizeof t, "Bought %g %s %s", e->qty, tk, e->side == SIDE_BUY ? "calls" : "puts"); break;
            case 6: snprintf(t, sizeof t, "Sold %g %s %s", e->qty, tk, e->side == SIDE_BUY ? "calls" : "puts"); break;
            case 7: snprintf(t, sizeof t, "%s options expired", tk); break;
            case 9: snprintf(t, sizeof t, "Insider trading fine, %s", tk); break;
            case 10: snprintf(t, sizeof t, "Tax%s%s", tk[0] ? " on " : "", tk); break;
            default: snprintf(t, sizeof t, "%s %s at %s", tk, q, p);
        }
        open_('['); S(date_s(e->day, -1)); S(t); M(fabs(e->pnl)); N(e->pnl); N(G.day - e->day); M(e->cash_after); close_(']');
    }
    close_(']');
}
static void rev_json(const char *k, const RevTrade *t) {
    ARR(k);
    for (int i = 0; i < REV_TOP; i++) if (t[i].tk[0]) { open_('['); S(t[i].tk); N(t[i].side); M(fabs(t[i].pnl)); N(t[i].pnl); N(t[i].pct); N((t[i].t_close - t[i].t_open) / HOURS_PER_DAY); close_(']'); }
    close_(']');
}
static void q_stats(void) {
    double eq = equity_of(0); if (!(eq > 0)) eq = 1;
    double mix[NUM_STOCK_SECTORS + 4] = { 0 }, beta = 0, cbeta = 0, shock = 0, gross = 0;
    for (int i = 0; i < G.nassets; i++) if (G.ppos[i]) {
        const Asset *a = &G.a[i]; double v = G.ppos[i] * a->price; gross += fabs(v);
        if (a->crypto) { cbeta += v * a->beta; mix[NUM_STOCK_SECTORS + 2] += v; continue; }
        beta += v * a->beta; shock += v * rate_shock(i, 0.01f);
        if (a->bond) mix[NUM_STOCK_SECTORS + 1] += v; else if (a->etf && a->etf_sec == 255) mix[NUM_STOCK_SECTORS] += v;
        else mix[a->sector < NUM_STOCK_SECTORS ? a->sector : 0] += v;
    }
    mix[NUM_STOCK_SECTORS + 3] = opt_value();
    int n = G.hist_n, nr = 0; double peak = 0, mdd = 0, sum = 0, sq = 0, pe = 0;
    for (int k = 0; k < n; k++) {
        double e = G.eq_hist[(G.hist_pos - n + k + HIST * 4) % HIST];
        if (e > peak) peak = e;
        if (peak > 0) mdd = fmax(mdd, 1 - e / peak);
        if (k && pe > 0) { double r = e / pe - 1; sum += r; sq += r * r; nr++; }
        pe = e;
    }
    double mean = nr ? sum / nr : 0, sd = nr > 1 ? sqrt(fmax(sq / nr - mean * mean, 0)) : 0;
    ARR("risk");
    PAIR("Stock beta", "%.2f", beta / eq); PAIR("Crypto beta", "%.2f", cbeta / eq); PAIR("Invested", "%.0f%%", gross / eq * 100);
    PAIR("Worst drop", "%.1f%%", mdd * 100); PAIR("Sharpe ratio", "%.2f", sd > 1e-9 ? (mean - G.m.rate / DAYS_PER_YEAR) / sd * sqrt(DAYS_PER_YEAR) : 0.0);
    pair_m("If rates rise 1%", shock); pair_m("If stocks fall 10%", -0.1 * beta);
    close_(']');
    static const char *const X[] = { "Total market", "Bonds", "Crypto", "Options" };
    ARR("mix");
    for (int k = 0; k < NUM_STOCK_SECTORS + 4; k++) if (mix[k]) { open_('['); S(k < NUM_STOCK_SECTORS ? sector_name(k) : X[k - NUM_STOCK_SECTORS]); N(mix[k] / eq); close_(']'); }
    close_(']');
    ARR("rev");
    PAIR("Closed trades", "%lu", (unsigned long)G.rv_n); PAIR("Win rate", "%.0f%%", G.rv_n ? 100.0 * G.rv_wins / G.rv_n : 0.0);
    pair_m("Average win", G.rv_wins ? G.rv_won / G.rv_wins : 0); pair_m("Average loss", G.rv_n > G.rv_wins ? G.rv_lost / (G.rv_n - G.rv_wins) : 0);
    PAIR("Average hold", "%.1f days", G.rv_n ? G.rv_hours / G.rv_n / HOURS_PER_DAY : 0.0);
    close_(']');
    rev_json("best", G.rv_best); rev_json("worst", G.rv_worst);
}
typedef struct { int d, held, ai; char t[56]; } Cal;
static int cal_cmp(const void *a, const void *b) { return ((const Cal *)a)->d - ((const Cal *)b)->d; }
static void cal_add(Cal *c, int *n, int d, int ai, const char *fmt, ...) {
    if (*n >= 1200 || d < G.day || d > G.day + 42) return;
    Cal *e = &c[(*n)++]; e->d = d; e->ai = ai; e->held = ai >= 0 && G.ppos[ai] != 0;
    va_list a; va_start(a, fmt); vsnprintf(e->t, sizeof e->t, fmt, a); va_end(a);
}
static void q_eco(void) {
    KN("phase", G.m.phase); KN("left", G.m.phase_left);
    ARR("phases"); for (int i = 0; i < NUM_PHASES; i++) S(phase_name(i)); close_(']');
    ARR("stats");
    PAIR("GDP growth", "%+.1f%%", G.m.gdp * 100); PAIR("Inflation", "%.1f%%", G.m.infl * 100); PAIR("Policy rate", "%.2f%%", G.m.rate * 100);
    PAIR("Unemployment", "%.1f%%", G.m.unemp * 100); PAIR("2-year yield", "%.2f%%", G.m.y2 * 100); PAIR("10-year yield", "%.2f%%", G.m.y10 * 100);
    PAIR("Credit spread", "%.2f%%", G.m.hy * 100); PAIR("Crypto cycle", "%s", G.m.c_bull ? "Bull" : "Bear");
    close_(']');
    KN("mood", G.m.sentiment); KN("cmood", G.m.c_sent); KN("inv", G.m.inverted);
    int n = G.hist_n < 252 ? G.hist_n : 252;
#define HS(k, X) do { ARR(k); for (int q_ = n; q_ > 0; q_--) { int x = (G.hist_pos - q_ + HIST * 2) % HIST; N(X); } close_(']'); } while (0)
    HS("y2", G.y2_hist[x] / 100.0); HS("y10", G.y10_hist[x] / 100.0); HS("idx", G.idx_hist[x]); HS("cidx", G.cidx_hist[x]);
    ARR("sec");
    for (int s = 0; s < NUM_STOCK_SECTORS; s++) {
        double v = 0, p1 = 0, p20 = 0;
        for (int i = 0; i < G.nstocks; i++) {
            const Asset *a = &G.a[i]; if (a->sector != s || a->delisted) continue;
            int av = bars_available(i) < 20 ? bars_available(i) : 20;
            v += (double)a->price * a->shares; p1 += (double)a->prev_close * a->shares;
            p20 += (double)(av > 0 ? bar_close(a, (G.hist_pos - av + HIST * 2) % HIST) : a->price) * a->shares;
        }
        if (v > 0) { open_('['); S(sector_name(s)); N(p1 > 0 ? v / p1 - 1 : 0); N(p20 > 0 ? v / p20 - 1 : 0); close_(']'); }
    }
    close_(']');
    static Cal c[1200]; int m = 0;
    for (int d = G.day; d <= G.day + 42; d++) { if (d % 42 == 20) cal_add(c, &m, d, -1, "Central bank rate decision"); if (d % 21 == 7) cal_add(c, &m, d, -1, "Jobs report"); }
    for (int i = 0; i < G.nassets; i++) {
        const Asset *a = &G.a[i]; if (a->delisted || asset_hidden(a)) continue;
        if (is_stock(a)) { if (CFG.f_earnings) cal_add(c, &m, G.day + (EARN_PERIOD - (G.day + a->earn_off) % EARN_PERIOD) % EARN_PERIOD, i, "%s reports earnings", a->tk); if (a->div_day >= 0) cal_add(c, &m, a->div_day, i, "%s pays a dividend", a->tk); }
        else if (a->crypto && !a->stable) { if (a->unlock_day >= 0) cal_add(c, &m, a->unlock_day, i, "%s unlocks %d%% of supply", a->tk, a->unlock_pct); if (a->supply_day >= 0) cal_add(c, &m, a->supply_day, i, "%s %s", a->tk, a->sector == SEC_C_L1 ? "halving" : "token burn"); }
        else if (a->bond) cal_add(c, &m, G.day + (21 - (G.day + a->earn_off) % 21) % 21, i, "%s pays interest", a->tk);
    }
    if (CFG.f_options) for (int k = 0; k < 3; k++) cal_add(c, &m, opt_expiry(k), -1, "Options expire");
    qsort(c, (size_t)m, sizeof *c, cal_cmp);
    ARR("cal"); for (int k = 0; k < m && k < 60; k++) { open_('['); N(c[k].d - G.day); S(c[k].t); N(c[k].held); N(c[k].ai); close_(']'); } close_(']');
}
static float acc_ret(int w) { return G.acc[w].start > 0 ? (float)(equity_of(w) / G.acc[w].start - 1) : 0; }
static float rk[MAX_ACCTS];
static int rk_cmp(const void *a, const void *b) { float x = rk[*(const int *)a], y = rk[*(const int *)b]; return x < y ? 1 : x > y ? -1 : 0; }
static void q_funds(void) {
    static int ids[MAX_ACCTS]; int n = 0;
    for (int w = 0; w <= G.nbrokers; w++) if (w == 0 || G.acc[w].active) { rk[w] = acc_ret(w); ids[n++] = w; }
    qsort(ids, (size_t)n, sizeof *ids, rk_cmp);
    ARR("rows");
    for (int k = 0; k < n; k++) { int w = ids[k]; open_('['); N(w); S(w ? G.acc[w].name : "You"); S(w ? strat_name(G.acc[w].strat) : "Player"); M(equity_of(w)); N(rk[w]); close_(']'); }
    close_(']');
}
static void q_fund(int w) {
    if (w < 0 || w > G.nbrokers) return;
    KS("name", w ? G.acc[w].name : "You"); KS("strat", w ? strat_name(G.acc[w].strat) : "Player"); KM("eq", equity_of(w)); KM("cash", G.acc[w].cash); KN("ret", acc_ret(w)); KN("trades", G.acc[w].trades);
    ARR("rows");
    for (int i = 0; i < G.nassets; i++) { double p = pos_of(w, i); if (fabs(p * G.a[i].price) >= 1) { char q[24]; fmt_qty(q, &G.a[i], (float)p); open_('['); N(i); S(G.a[i].tk); S(q); M(p * G.a[i].price); N(fabs(p * G.a[i].price)); close_(']'); } }
    close_(']');
}
static void q_bank(void) {
    double debt = bank_debt(), lim = credit_limit();
    KS("grade", credit_name(credit_grade())); KN("gi", credit_grade()); KM("debt", debt); KN("debtv", debt); KM("lim", lim); KN("limv", lim);
    KM("room", borrow_room()); KN("roomv", borrow_room()); KM("dep", bank_deposits()); KM("free", free_cash(0)); KN("freev", free_cash(0));
    KM("in", G.bank_int_in); KM("out", G.bank_int_out); KN("sav", savings_rate());
    ARR("rows");
    for (int b = 0; b < NBANKS; b++) {
        open_('{'); KN("b", b); KS("name", bank_name(b)); KN("lend", bank_lending(b)); KN("stress", bank_stress(b)); KN("health", bank_health(b));
        KN("dr", bank_dep_rate(b)); KN("lr", bank_line_rate(b)); KM("dep", G.bk_dep[b]); KN("depv", G.bk_dep[b]); KM("owe", bank_debt_at(b)); KN("owev", bank_debt_at(b)); KM("earned", G.bk_earned[b]);
        KS("tie", G.bk_ai[b] < G.nassets ? G.a[G.bk_ai[b]].tk : "");
        static const int T[] = { 3, 6, 12, 24, 36, 60, 120, 240, 360 };
        ARR("terms"); for (int k = 0; k < 9; k++) { open_('['); N(T[k]); N(bank_term_rate(b, T[k])); close_(']'); } close_(']');
        close_('}');
    }
    close_(']');
    ARR("loans");
    for (int k = 0; k < MAX_TLOANS; k++) if (G.tl_amt[k] > 0) { open_('['); S(bank_name(G.tl_bank[k])); M(G.tl_amt[k]); N(G.tl_rate[k]); N(G.tl_start[k] + G.tl_days[k] - G.day); M(tloan_payment(k)); N(tloan_next_due(k)); N(G.tl_pay[k]); close_(']'); }
    close_(']');
}
static void q_drv(void) {
    static const char *const NM[] = { "Stock index future", "Crude oil future", "Gold future", "Euro / US dollar", "British pound / US dollar", "US dollar / Japanese yen", "Australian / US dollar" };
    KM("free", free_cash(0)); KM("margin", drv_margin()); KN("exp", drv_days_left());
    ARR("rows");
    for (int i = 0; i < NUM_DRV; i++) {
        const Drv *d = &G.d[i]; float p = drv_price(i); char b[24];
        open_('{'); KN("i", i); KS("tk", DRV_TK[i]); KS("name", NM[i]); KN("fut", i < NUM_FUT);
        snprintf(b, sizeof b, p >= 1000 ? "%.1f" : p >= 20 ? "%.2f" : "%.5f", p); KS("ps", b); KN("dc", d->prev > 0 ? p / d->prev - 1 : 0);
        KN("q", d->qty); KN("step", drv_step(i)); KM("not", drv_notional(i, drv_step(i), p));
        double pnl = d->qty ? drv_pnl(i, d->qty, d->avg, p) : 0; KM("pnl", fabs(pnl)); KN("pnlv", pnl); snprintf(b, sizeof b, "%.5g", d->avg); KS("avg", b);
        int n = G.d_hist_n < DRV_HIST ? G.d_hist_n : DRV_HIST;
        ARR("h"); for (int k = n; k > 0; k--) N(d->base * exp(d->h[(G.d_hist_pos - k + DRV_HIST * 2) % DRV_HIST] / 4096.0)); N(p); close_(']');
        close_('}');
    }
    close_(']');
    const char *no = scn_forbids(R_FUT); if (no) KS("no", no);
}
static void q_opts(int i, int e) {
    if (!okai(i)) return;
    if (e < 0 || e > 2) e = 0;
    KS("tk", G.a[i].tk); KP("ps", G.a[i].price); KN("p", G.a[i].price); KM("free", free_cash(0)); KN("freev", free_cash(0));
    ARR("exp"); for (int k = 0; k < 3; k++) { open_('['); N(opt_expiry(k)); N(opt_expiry(k) - G.day); S(date_s(opt_expiry(k), -1)); close_(']'); } close_(']');
    int ex = opt_expiry(e);
    ARR("rows");
    for (int k = -3; k <= 3; k++) {
        float s = opt_strike(i, k);
        open_('['); N(s); P(s);
        for (int c = 1; c >= 0; c--) { P(opt_bid(i, c, s, ex)); P(opt_ask(i, c, s, ex)); N(opt_ask(i, c, s, ex)); N(opt_delta(i, c, s, ex)); }
        close_(']');
    }
    close_(']');
    KN("feeb", opt_fee(1));
    const char *no = scn_forbids(R_OPTS); if (no) KS("no", no);
}
static void q_saves(void) {
    ARR("rows");
    for (int s = 0; s < NUM_SAVE_SLOTS; s++) {
        int32_t d = 0; double e = 0; uint32_t sd = 0; int ok = slot_info(s, &d, &e, &sd);
        open_('['); N(s); N(ok != 0); N(d + 1); if (ok) M(e); else S(""); N(sd); S(ok ? date_s(d, -1) : ""); close_(']');
    }
    close_(']');
}
static void form_row(int id, int type, const char *label, const char *val, const char *hint) {
    char l[64]; while (*label == ' ') label++;
    snprintf(l, sizeof l, "%s", label);
    if (!type) { char *p = strstr(l, "  ("); if (p) *p = 0; for (int i = 1; l[i]; i++) if (l[i] >= 'A' && l[i] <= 'Z') l[i] += 32; }
    open_('['); N(id); N(type); S(l); S(val); S(hint); close_(']');
}
static void q_settings(void) {
    ARR("rows"); const char *l; char v[64];
    for (int i = 0;; i++) { int t = setx_row(i, &l, v); if (t == -1) break; if (t >= 0) form_row(i, t, l, v, ""); }
    close_(']');
}
static void q_editor(void) {
    ARR("rows"); const char *l, *h; char v[64];
    for (int f = 0; f < scx_count(); f++) { int t = scx_row(f, &l, v, sizeof v, &h); if (t >= 0) form_row(f, t, l, v, h); }
    close_(']');
}
static void q_admin(void) {
    ARR("groups");
    for (int g = 0; g < adx_groups(); g++) {
        int n; const char *nm = adx_group(g, &n);
        open_('['); S(nm); open_('['); for (int i = 0; i < n; i++) if (adx_cmd(g, i)) { open_('['); N(i); S(adx_cmd(g, i)); close_(']'); } close_(']'); close_(']');
    }
    close_(']');
}
static void q_admargs(void) {
    ARR("rows"); char l[32]; const char *v;
    for (int f = 0;; f++) { int t = adx_arg(f, l, sizeof l, &v); if (!t) break; if (t == 1) form_row(f, 1, l, v, ""); }
    close_(']');
}
static void def_json(const Custom *c) {
    static const char *const GL[] = { "Reach a net worth of", "Finish with at least", "Beat the index fund", "Profit on short sales of", "Finish in the", "Finish with" };
    char t[48], m[32]; tv_text(t, sizeof t, c->goal, c->tv); fmt_money(m, cash_of(c->ci));
    KS("name", c->name); KS("desc", c->desc); K("goal"); F("%s %s", GL[c->goal % NUM_GL], t); K("time"); F("%d month%s", c->months, c->months == 1 ? "" : "s"); KS("cash", m);
    char r[96] = ""; int R = c->restr;
    snprintf(r, sizeof r, "%s%s%s%s", R & R_SHORT ? "No shorting. " : "", R & R_CRYPTO ? "No crypto. " : "", R & R_OPTS ? "No options. " : "", R & R_FUT ? "No futures. " : "");
    if (c->inv) { size_t n = strlen(r); snprintf(r + n, sizeof r - n, "Keep %d%% invested. ", c->inv * 5); }
    if (c->flr) { size_t n = strlen(r); snprintf(r + n, sizeof r - n, "Never fall below %d%%.", c->flr * 5); }
    KS("rules", r); KN("tried", c->tried); KN("won", c->won); KN("best", c->best); KN("short", c->goal == GL_SHORT);
}
static void q_scen(uint32_t code) {
    ARR("built");
    for (int i = 0; i < NUM_SCEN; i++) {
        Custom c; custom_builtin(i, &c);
        open_('{'); def_json(&c); K("text"); F("%s %s %s %s", SCEN_DESC[i][0], SCEN_DESC[i][1], SCEN_DESC[i][2], SCEN_DESC[i][3]);
        KS("title", SCEN_NAME[i]); KN("rt", REC.stried[i]); KN("rw", REC.sdone[i]); KN("rb", REC.best[i]); close_('}');
    }
    close_(']');
    if (code < 100000 || code > 999999) code = scn_random_code();
    Custom c; memset(&c, 0, sizeof c); custom_from_code(code, &c);
    OBJ("chal"); KN("code", code); def_json(&c); KN("cw", REC.cwon); KN("cp", REC.cplayed); close_('}');
    ARR("own"); char f[64];
    for (int k = 0; custom_nth(k, f, sizeof f); k++) { if (!custom_load(f, &c)) continue; open_('{'); KN("k", k); KN("chal", c.type == CT_CHAL); def_json(&c); close_('}'); }
    close_(']');
}

const char *api_get(const char *w) {
    char n[16] = ""; double a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
    sscanf(w, "%15s %lf %lf %lf %lf %lf %lf", n, &a, &b, &c, &d, &e, &f);
    jn_ = 0; open_('{');
    if (!strcmp(n, "top")) q_top();
    else if (!strcmp(n, "saves")) q_saves();
    else if (!strcmp(n, "settings")) q_settings();
    else if (!strcmp(n, "editor")) q_editor();
    else if (!strcmp(n, "scen")) q_scen((uint32_t)a);
    else if (!strcmp(n, "new")) { KN("ns", CFG.stocks); KN("nc", CFG.coins); KN("nb", CFG.brokers); KN("cash", start_cash_value(CFG.start_cash)); KN("seed", hash32(plat_ms() ^ 0xA5A5) % 1000000); KN("mxs", MAX_STOCKS); KN("mxc", MAX_COINS); KN("mxb", MAX_BROKERS); }
    else if (!U.have_game) { }
    else if (!strcmp(n, "market")) q_market((int)a, (int)b, (int)c);
    else if (!strcmp(n, "heat")) q_heat((int)a);
    else if (!strcmp(n, "asset")) q_asset((int)a);
    else if (!strcmp(n, "bars")) q_bars((int)a, (int)b);
    else if (!strcmp(n, "est")) q_est((int)a, (int)b & 3, (int)c, d, e, (int)f);
    else if (!strcmp(n, "port")) q_port((int)a);
    else if (!strcmp(n, "orders")) q_orders();
    else if (!strcmp(n, "log")) q_log();
    else if (!strcmp(n, "stats")) q_stats();
    else if (!strcmp(n, "news")) news_json(-1, 48);
    else if (!strcmp(n, "eco")) q_eco();
    else if (!strcmp(n, "funds")) q_funds();
    else if (!strcmp(n, "fund")) q_fund((int)a);
    else if (!strcmp(n, "bank")) q_bank();
    else if (!strcmp(n, "drv")) q_drv();
    else if (!strcmp(n, "opts")) q_opts((int)a, (int)b);
    else if (!strcmp(n, "goal")) { if (G.scn.kind) goal_json(); }
    else if (!strcmp(n, "admin")) q_admin();
    else if (!strcmp(n, "admargs")) q_admargs();
    close_('}');
    return jb;
}

/* ---------- commands ---------- */
static char res[96]; static int res_ok;
static void say(int ok, const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(res, sizeof res, fmt, a); va_end(a); res_ok = ok; }
static void from_ui(void) {   /* the old command line answered through ui_msg */
    if (U.msg[0]) { res_ok = U.msg_col != C_DN; snprintf(res, sizeof res, "%s", U.msg); U.msg[0] = 0; }
}
static void begin(void) {
    U.have_game = 1; U.running = 0; U.speed = CFG.speed; U.custom_ms = 0; U.cur = 0; U.screen = SCR_MARKET;
    U.msg[0] = EV.msg[0] = 0; EV.flags = 0;
}
static void d_order(double *v) {
    int i = (int)v[0]; if (!okai(i)) return;
    const Asset *a = &G.a[i];
    Order o; memset(&o, 0, sizeof o);
    o.asset = (uint16_t)i; o.side = (uint8_t)((int)v[1] & 3); o.type = (uint8_t)v[2];
    o.qty = qty_round(0, i, o.side, (float)v[3]);
    if (o.type == OT_LIMIT) o.price = tick_round(a, (float)v[4]);
    if (o.type == OT_STOP) o.stop = tick_round(a, (float)v[4]);
    if (o.type == OT_TRAIL) o.trail = (float)v[5];
    if (o.type == OT_TWAP) o.twap_n = (uint8_t)clampf((float)v[6], 2, 35);
    o.gtc = o.type == OT_LIMIT && v[7] != 0;
    if (o.side == SIDE_BUY || o.side == SIDE_SHORT) { o.sl = v[8] > 0 ? tick_round(a, (float)v[8]) : 0; o.tp = v[9] > 0 ? tick_round(a, (float)v[9]) : 0; }
    if (!(o.qty > 0)) { say(0, "Choose an amount first"); return; }
    /* changing an order: the old one steps aside, and comes back if the new one is refused */
    Order *old = v[10] > 0 ? find_order((uint32_t)v[10]) : NULL, keep;
    if (v[10] > 0 && (!old || old->owner != 0)) { say(0, "That order already filled"); return; }
    if (old) { keep = *old; o.oco = keep.oco; old->active = 0; }
    uint32_t id = place_order(&o, res, sizeof res);
    if (!id && old) *old = keep;
    res_ok = id != 0;
}
const char *api_do(const char *cmd) {
    char n[16] = ""; double v[12] = { 0 };
    sscanf(cmd, "%15s %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf", n, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10);
    int i = (int)v[0], j = (int)v[1]; char m[32], line[64];
    res[0] = 0; res_ok = 1; take_msgs(); EV.msg[0] = 0;
    if (!strcmp(n, "new")) {
        NewGameOpts o = { (uint32_t)v[0], v[1], (int)v[2], (int)v[3], (int)v[4] };
        if (o.nstocks == 0 && o.ncoins < 2) o.ncoins = 2;
        world_new(&o); begin();
    } else if (!strcmp(n, "load")) {
        int r = load_game(i);
        if (r > 0) { begin(); say(1, r == 2 ? "Loaded (this file was edited outside the game)" : "Loaded"); } else say(0, r < 0 ? "That file is not a PicoMarket save" : "That slot is empty");
    } else if (!strcmp(n, "del")) { int ok = delete_save(i); say(ok, ok ? "Deleted" : "Could not delete it"); }
    else if (!strcmp(n, "scn") || !strcmp(n, "chal") || !strcmp(n, "custom") || !strcmp(n, "edplay")) {
        Custom c; char f[64]; int ok = 1;
        if (n[0] == 's') custom_builtin(i, &c); else if (n[0] == 'e') c = *scx_def();
        else if (n[1] == 'u') ok = custom_nth(i, f, sizeof f) && custom_load(f, &c); else custom_from_code((uint32_t)v[0], &c);
        if (!ok) say(0, "Could not read that scenario");
        else if (c.goal == GL_SHORT && !CFG.f_short) say(0, "Turn on short selling in Settings first");
        else { if (n[0] == 's') scn_start(i); else if (n[0] == 'c' && n[1] == 'h') scn_challenge((uint32_t)v[0]); else scn_apply(&c, SK_CUSTOM, n[0] == 'c'); begin(); }
    } else if (!strcmp(n, "customdel")) { Custom c; char f[64]; int ok = custom_nth(i, f, sizeof f) && custom_load(f, &c) && custom_delete(&c); say(ok, ok ? "Deleted" : "Could not delete it"); }
    else if (!strcmp(n, "edit")) {                       /* 0 new, 1 a copy of built-in j, 2 own j, 3 the running game */
        Custom c; char f[64];
        if (i == 0) scx_open(NULL, 0); else if (i == 1) { custom_builtin(j, &c); scx_open(&c, 0); }
        else if (i == 2) { if (custom_nth(j, f, sizeof f) && custom_load(f, &c)) scx_open(&c, 1); else say(0, "Could not read it"); }
        else scx_open(&G.scn.def, 0);
        U.msg[0] = 0;
    } else if (!strcmp(n, "edstep")) scx_step(i, j);
    else if (!strcmp(n, "edsave")) { res_ok = scx_save(); from_ui(); if (res_ok) say(1, "Saved"); }
    else if (!strcmp(n, "set")) setx_step(i, j);
    else if (!strcmp(n, "setsave")) { settings_apply(); settings_save(); }
    else if (!strcmp(n, "defaults")) { settings_defaults(); CFG.tour = 0; settings_apply(); settings_save(); say(1, "Settings are back to normal"); }
    else if (!strcmp(n, "keep")) api_leave();
    else if (!strcmp(n, "reload")) { settings_load(); settings_apply(); records_load(); }
    else if (!U.have_game) say(0, "Start a game first");
    else if (!strcmp(n, "run")) { U.running = i; U.next_tick = plat_ms() + speed_ms(); }
    else if (!strcmp(n, "speed")) { U.speed = i < 0 ? 0 : i >= NSPEED ? NSPEED - 1 : i; U.custom_ms = 0; U.next_tick = plat_ms() + speed_ms(); }
    else if (!strcmp(n, "step")) { U.running = 0; step_hours(i); }
    else if (!strcmp(n, "home")) { U.running = 0; api_leave(); U.have_game = 0; }
    else if (!strcmp(n, "save")) { int ok = i >= 1 && i < NUM_SAVE_SLOTS && save_game(i) > 0; journal_flush(); say(ok, ok ? "Saved to slot %d" : "Saving failed: is the phone's storage full?", i); }
    else if (!strcmp(n, "order")) d_order(v);
    else if (!strcmp(n, "cancel")) { Order *o = find_order((uint32_t)v[0]); int ok = o && o->owner == 0; if (ok) cancel_order(o->id); say(ok, ok ? "Order cancelled" : "That order is already gone"); }
    else if (!strcmp(n, "cancelall")) say(1, "%d orders cancelled", cancel_matching(0, -1));
    else if (!strcmp(n, "closeall")) { run_command("close all"); from_ui(); }
    else if (!strcmp(n, "watch") && okai(i)) { int had = G.nwatch; snprintf(line, sizeof line, "watch %s", G.a[i].tk); run_command(line); from_ui(); if (G.nwatch == had) say(0, "The watchlist is full (%d)", MAX_WATCH); }
    else if (!strcmp(n, "alert") && okai(i)) {
        int k = 0; while (k < MAX_ALERTS && G.alerts[k].active) k++;
        if (k == MAX_ALERTS) say(0, "All %d alerts are in use", MAX_ALERTS);
        else { Alert *a = &G.alerts[k]; a->active = 1; a->asset = (uint16_t)i; a->above = j != 0; a->price = tick_round(&G.a[i], (float)v[2]); fmt_price(m, a->price); say(1, "Alert set at %s", m); }
    }
    else if (!strcmp(n, "unalert") && i >= 0 && i < MAX_ALERTS) { G.alerts[i].active = 0; say(1, "Alert removed"); }
    else if (!strcmp(n, "dep")) { int ok = bank_deposit(i, v[1]); fmt_money(m, v[1]); if (ok) say(1, "Deposited %s", m); else say(0, "%s", EV.msg); }
    else if (!strcmp(n, "wd")) { double g = bank_withdraw(i, v[1]); fmt_money(m, g); say(g > 0, g > 0 ? "Withdrew %s" : "Nothing to withdraw", m); }
    else if (!strcmp(n, "bor")) { int ok = v[2] > 0 ? bank_borrow_term(i, v[1], (int)v[2], (int)v[3]) >= 0 : bank_borrow(i, v[1]); fmt_money(m, v[1]); if (ok) say(1, "Borrowed %s", m); else say(0, "%s", EV.msg[0] ? EV.msg : "The bank said no"); }
    else if (!strcmp(n, "rep")) { double g = bank_repay(i, v[1]); fmt_money(m, g); say(g > 0, g > 0 ? "Repaid %s" : "No free cash to repay with", m); }
    else if (!strcmp(n, "opt") && okai(i)) res_ok = opt_buy(i, j, (float)v[2], (int)v[3], (float)v[4], res, sizeof res) > 0, res[0] ? (void)0 : say(res_ok, res_ok ? "Bought %g %s %s" : "The order was refused", v[4], G.a[i].tk, j ? "calls" : "puts");
    else if (!strcmp(n, "optsell")) res_ok = opt_sell(i, (float)v[1], res, sizeof res) > 0;
    else if (!strcmp(n, "drv") && i >= 0 && i < NUM_DRV) res_ok = drv_trade(i, v[1], res, sizeof res) > 0;
    else if (!strcmp(n, "admpick")) adx_pick(i, j);
    else if (!strcmp(n, "admstep")) adx_step(i, j);
    else if (!strcmp(n, "admrun")) { adx_run(); from_ui(); }
    else if (!strcmp(n, "seen")) G.scn.seen = 1;
    else say(0, "Unknown command");
    /* what the engine said on the way (a fill, a margin call) still shows, unless it repeats the answer */
    if (res[0] && !strcmp(res, EV.msg)) EV.msg[0] = 0;
    if (res[0]) U.msg[0] = 0;
    take_msgs();
    jn_ = 0; open_('{'); KN("ok", res_ok); KS("msg", res); close_('}');
    return jb;
}
