/* Market microstructure: market maker book, matching, accounts, orders. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "game.h"
#include "settings.h"

#define MAX_SLIP 0.06f          /* market orders stop 6% through the touch */
#define SHORT_LOCK 1.5f         /* short positions lock 150% of their value */
#define MARGIN_CALL 0.30f       /* equity below 30% of short exposure */

/* ---------- prices & book geometry ---------- */
float tick_round(const Asset *a, float p) {
    if (p <= 0) return p;
    float t;
    if (!a->crypto) t = p >= 1.0f ? 0.01f : 0.0001f;
    else {
        /* crypto trades on a fine relative grid: ~5 significant digits */
        float e = floorf(log10f(p));
        t = powf(10.0f, e - 4);
    }
    float r = roundf(p / t) * t;
    return r > 0 ? r : t;
}

/* in a flash crash spreads widen and the book thins out */
static float wide(void) { return G.m.flash ? 5.0f : 1.0f; }
float ask_of(const Asset *a) { return a->stable ? 1.0001f : a->mid * (1 + a->spread * 0.5f * wide()); }
float bid_of(const Asset *a) { return a->stable ? 0.9999f : a->mid * (1 - a->spread * 0.5f * wide()); }

/* units per book level and price step between levels (fraction) */
float lvl_size(const Asset *a) { return a->adv / HOURS_PER_DAY * 0.04f / (wide() * wide() * 0.4f + 0.6f) + 1e-6f; }
float lvl_step(const Asset *a) {
    float sd = a->vol / sqrtf((float)DAYS_PER_YEAR);
    /* consuming ~1/4 of a day's volume moves the price about one daily sigma */
    float levels = (a->adv * 0.25f) / (a->adv / HOURS_PER_DAY * 0.04f + 1e-6f);   /* normal depth: thin books step the same */
    float s = sd / levels;
    return s < 1e-6f ? 1e-6f : s;
}

float fee_rate(const Asset *a) { return a->crypto ? 0.0015f : 0.0005f; }

/* what the player pays: depends on the fee setting */
double player_fee(const Asset *a, double notional) {
    if (G.freetrade || CFG.fees == FEE_NONE || notional <= 0) return 0;
    if (CFG.fees == FEE_FLAT) return 5.0;
    double f = notional * fee_rate(a);
    return (f < 1.0 && !a->crypto) ? 1.0 : f;
}

/* order sizes: bond funds trade in whole units; stocks and index funds down
 * to 0.001 of a share; coins down to 0.0001 */
float lot_round(const Asset *a, float q) {
    if (a->bond) return floorf(q + 1e-4f);
    if (q >= 10000) return floorf(q);
    if (!a->crypto) return floorf(q * 1000.0f + 1e-3f) / 1000.0f;
    if (q >= 100) return floorf(q);
    return floorf(q * 10000.0f) / 10000.0f;
}

/* ---------- positions ----------
 * The player has a full table (G.ppos/G.pavg). An AI fund holds up to MAX_HOLD
 * positions in slots 0..nhold-1; G.held has a bit per fund for a quick "none". */
int pos_room(int who, int ai) {
    if (who == 0) return 1;
    return hold_slot(who, ai) >= 0 || G.acc[who].nhold < MAX_HOLD;
}

void pos_put(int who, int ai, double q, float avg) {
    if (who == 0) { G.ppos[ai] = q; G.pavg[ai] = q != 0 ? avg : 0; return; }
    Account *c = &G.acc[who];
    int byte = (who - 1) >> 3; uint8_t bit = (uint8_t)(1 << ((who - 1) & 7));
    int s = hold_slot(who, ai);
    if (q == 0) {
        if (s < 0) return;
        int last = c->nhold - 1;
        if (s != last) { c->h_ai[s] = c->h_ai[last]; c->h_q[s] = c->h_q[last]; c->h_avg[s] = c->h_avg[last]; }
        c->h_ai[last] = 0; c->h_q[last] = 0; c->h_avg[last] = 0;
        c->nhold--; G.held[ai][byte] &= (uint8_t)~bit;
        return;
    }
    if (s < 0) {
        if (c->nhold >= MAX_HOLD) return;   /* callers check pos_room first */
        s = c->nhold++;
        c->h_ai[s] = (uint16_t)ai; G.held[ai][byte] |= bit;
    }
    c->h_q[s] = q; c->h_avg[s] = avg;
}

void acc_reindex(int who) {
    Account *c = &G.acc[who];
    int byte = (who - 1) >> 3; uint8_t bit = (uint8_t)(1 << ((who - 1) & 7));
    for (int i = 0; i < MAX_ASSETS; i++) G.held[i][byte] &= (uint8_t)~bit;
    if (c->nhold > MAX_HOLD) c->nhold = MAX_HOLD;
    int n = 0;
    for (int k = 0; k < c->nhold; k++) {   /* drop bad, empty or repeated entries, keep the rest packed */
        int ai = c->h_ai[k];
        if (ai >= G.nassets || c->h_q[k] == 0 || (G.held[ai][byte] & bit)) continue;
        c->h_ai[n] = (uint16_t)ai; c->h_q[n] = c->h_q[k]; c->h_avg[n] = c->h_avg[k];
        G.held[ai][byte] |= bit; n++;
    }
    for (int k = n; k < MAX_HOLD; k++) { c->h_ai[k] = 0; c->h_q[k] = 0; c->h_avg[k] = 0; }
    c->nhold = (uint8_t)n;
}

/* ---------- account valuation ---------- */
static double side_value(int who, int sign) {
    double v = 0;
    if (who == 0) {
        for (int i = 0; i < G.nassets; i++) { double q = G.ppos[i]; if (q * sign > 0) v += q * sign * G.a[i].price; }
    } else {
        const Account *c = &G.acc[who];
        for (int k = 0; k < c->nhold; k++) { double q = c->h_q[k]; if (q * sign > 0) v += q * sign * G.a[c->h_ai[k]].price; }
    }
    return v;
}
double long_value(int who)  { return side_value(who, 1); }
double short_value(int who) { return side_value(who, -1); }
double equity_of(int who) {
    return G.acc[who].cash + long_value(who) - short_value(who) + (who == OWNER_PLAYER ? opt_value() + drv_unreal() + bank_net() : 0);
}
double free_cash(int who) {
    return G.acc[who].cash - SHORT_LOCK * short_value(who) - (who == OWNER_PLAYER ? drv_margin() - drv_unreal() : 0);
}

/* ---------- logs ---------- */
static double last_fee;   /* player fees since the last log entry */

void log_player(int ai, int side, int kind, float qty, float price, float pnl) {
    LogEntry *e = &G.mylog[G.mylog_head];
    memset(e, 0, sizeof *e);
    e->day = G.day; e->hour = G.hour; e->asset = ai; e->side = side; e->kind = kind;
    e->qty = qty; e->price = price; e->pnl = pnl;
    e->cash_after = G.acc[0].cash;
    if (kind < 5) journal_trade(ai, side, kind, qty, price, (float)last_fee, pnl);
    last_fee = 0;
    e->pos_after = ai < G.nassets ? G.ppos[ai] : 0;
    G.mylog_head = (G.mylog_head + 1) % MAX_MYLOG;
    if (G.mylog_n < MAX_MYLOG) G.mylog_n++;
}

void add_tape(int who, int ai, int side, float qty, float price) {
    Tape *t = &G.tape[G.tape_head];
    t->day = G.day; t->hour = G.hour; t->asset = ai; t->owner = who; t->side = side;
    t->qty = qty; t->price = price;
    G.tape_head = (G.tape_head + 1) % MAX_TAPE;
    if (G.tape_n < MAX_TAPE) G.tape_n++;
}

/* ---------- settlement ---------- */
static bool is_acct(int who) { return who != OWNER_MM && who != OWNER_RETAIL; }

/* dq > 0 buys, < 0 sells. Returns realized P&L of this fill. */
static float settle_acct(int who, int ai, float dq, float price) {
    Account *c = &G.acc[who];
    Asset *a = &G.a[ai];
    double old = pos_of(who, ai), nw = old + dq; float pnl = 0;
    float avg = avg_of(who, ai);
    if (old == 0 || (old > 0) == (dq > 0)) {
        avg = (float)((fabs(old) * avg + fabs(dq) * price) / fabs(nw));
    } else {
        float closing = fminf(fabs(dq), fabs(old));
        pnl = closing * (price - avg) * (old > 0 ? 1 : -1);
        c->realized += pnl;
        if (fabs(dq) > fabs(old) + 1e-9f) avg = price;
    }
    /* closing out: float order sizes can't hold a double position exactly */
    if (fabs(nw) < 1e-7f || (who == OWNER_PLAYER && fabs(nw) < fabs(old) * 1e-6)) nw = 0;
    if (who == OWNER_PLAYER && pnl) tax_gain(ai, ai, pnl);
    if (who == OWNER_PLAYER) review_fill(ai, a->tk, old, nw, pnl, fmax(fabs(old), fabs(nw)) * (old ? avg : price));
    if (nw == 0) avg = 0;
    /* short interest bookkeeping */
    double so = old < 0 ? -old : 0, sn = nw < 0 ? -nw : 0;
    a->short_int += sn - so;
    if (a->short_int < 0) a->short_int = 0;
    pos_put(who, ai, nw, avg);
    double notional = (double)fabsf(dq) * price;
    double fee;
    if (who == OWNER_PLAYER) fee = player_fee(a, notional);
    else { fee = notional * fee_rate(a); if (fee > 0 && fee < 1.0 && !a->crypto) fee = 1.0; }
    c->cash -= (double)dq * price + fee;
    c->fees += fee;
    c->trades++;
    if (who == OWNER_PLAYER) last_fee += fee;
    return pnl;
}

static void record_trade(int ai, float q, float price) {
    Asset *a = &G.a[ai];
    a->price = price;
    if (price > a->hi) a->hi = price;
    if (price < a->lo) a->lo = price;
    a->vol_today += q;
}

/* dividend reinvestment: like a broker's DRIP plan, units come at the current
 * price with no commission and no slippage; the market maker supplies them */
float drip_buy(int ai, double cash) {
    Asset *a = &G.a[ai];
    Account *c = &G.acc[OWNER_PLAYER];
    if (!(cash > 0) || !(a->price > 0) || G.ppos[ai] <= 0 || a->delisted) return 0;
    float q = lot_round(a, (float)(cash / a->price));
    if (q <= 0) return 0;
    double old = G.ppos[ai];
    G.pavg[ai] = (float)((old * G.pavg[ai] + (double)q * a->price) / (old + q));
    G.ppos[ai] = old + q;
    c->cash -= (double)q * a->price;
    a->mm_inv -= q;
    last_fee = 0;                               /* commission-free */
    log_player(ai, SIDE_BUY, 0, q, a->price, 0);
    return q;
}

/* ---------- position limits ---------- */
static float pending_qty(int owner, int ai, int side) {
    float s = 0;
    for (int i = 0; i < MAX_ORDERS; i++) {
        const Order *o = &G.ord[i];
        if (o->active && o->owner == owner && o->asset == ai && o->side == side && o->type != OT_STOP && o->type != OT_TRAIL)
            s += o->qty;
    }
    return s;
}

/* how many units may this account trade on this side at most (ignoring cash) */
float position_limit(int who, int ai, int side) {
    if (!is_acct(who)) return 1e30f;
    float p = (float)pos_of(who, ai);
    switch (side) {
        case SIDE_SELL:  return p > 0 ? p : 0;
        case SIDE_COVER: return p < 0 ? -p : 0;
        case SIDE_SHORT: return p > 0 || !pos_room(who, ai) ? 0 : 1e30f;
        default:         return p < 0 || !pos_room(who, ai) ? 0 : 1e30f;   /* BUY: cover a short first; AI funds need a free slot */
    }
}

/* An order size in whole lots, except when the player sells or covers everything:
   then it is the exact holding, so no sliver smaller than a lot is ever left behind
   (a 150.5-coin holding sold as 150, or 10.0004 shares sold as 10, closes out). */
float qty_round(int who, int ai, int side, float q) {
    const Asset *a = &G.a[ai];
    if (q > 0 && (side == SIDE_SELL || side == SIDE_COVER) && who == OWNER_PLAYER) {
        float held = position_limit(who, ai, side);
        if (held > 0 && q >= lot_round(a, held) * (1 - 1e-6f)) return held;
    }
    return lot_round(a, q);
}

/* units affordable at a given price for cash-consuming sides */
static float afford_at(int who, int ai, int side, float price) {
    if (!is_acct(who)) return 1e30f;
    if (side == SIDE_SELL || side == SIDE_COVER) return 1e30f;
    const Asset *a = &G.a[ai];
    double fc = free_cash(who);
    if (fc <= 0) return 0;
    float fr = fee_rate(a);
    if (side == SIDE_BUY) return (float)(fc / (price * (1 + fr)));
    if (side == SIDE_SHORT) return (float)(fc / (price * (SHORT_LOCK - 1 + fr)));
    return 1e30f;
}

float max_affordable(int who, int ai, int side) {
    const Asset *a = &G.a[ai];
    float lim = position_limit(who, ai, side);
    if (side == SIDE_BUY || side == SIDE_SHORT) {
        float px = side == SIDE_BUY ? ask_of(a) : bid_of(a);
        float q = afford_at(who, ai, side, px);
        /* allow for walking the book */
        float avg;
        for (int it = 0; it < 4; it++) {
            estimate_fill(ai, side, q, &avg);
            if (avg <= 0) break;
            q = afford_at(who, ai, side, avg) * 0.995f;
        }
        if (q < lim) lim = q;
    }
    return qty_round(who, ai, side, lim);
}

/* ---------- matching ---------- */
static Order *best_resting(int ai, bool buy_side_book, int exclude_owner, float cap) {
    /* buy_side_book: we want resting BUY orders (for an incoming sell) */
    Order *best = NULL;
    for (int i = 0; i < MAX_ORDERS; i++) {
        Order *o = &G.ord[i];
        if (!o->active || o->asset != ai || o->type != OT_LIMIT || o->owner == exclude_owner) continue;
        bool ob = (o->side == SIDE_BUY || o->side == SIDE_COVER);
        if (ob != buy_side_book) continue;
        if (buy_side_book) { if (o->price < cap) continue; if (!best || o->price > best->price) best = o; }
        else               { if (o->price > cap) continue; if (!best || o->price < best->price) best = o; }
    }
    return best;
}

static void on_order_fill(Order *o, float q, float px);

float estimate_fill(int ai, int side, float qty, float *avg_out) {
    const Asset *a = &G.a[ai];
    bool buy = (side == SIDE_BUY || side == SIDE_COVER);
    float a0 = buy ? ask_of(a) : bid_of(a);
    float L = lvl_size(a), st = lvl_step(a);
    float qmax = MAX_SLIP / st * L;
    float q = qty < qmax ? qty : qmax;
    float avg = buy ? a0 * (1 + st * q / (2 * L)) : a0 * (1 - st * q / (2 * L));
    if (a->stable) avg = a0;
    *avg_out = avg;
    return q;
}

/* Take liquidity. limit = 0 for a plain market order. */
float execute(int who, int ai, int side, float qty, float limit, float *avg_out) {
    Asset *a = &G.a[ai];
    bool buy = (side == SIDE_BUY || side == SIDE_COVER);
    if (avg_out) *avg_out = 0;
    if (a->halted) return 0;
    float lim = position_limit(who, ai, side);
    if (qty > lim) qty = lim;
    qty = qty_round(who, ai, side, qty);
    if (qty <= 0) return 0;

    float a0 = buy ? ask_of(a) : bid_of(a);
    float cap = buy ? a0 * (1 + MAX_SLIP) : a0 * (1 - MAX_SLIP);
    if (limit > 0) cap = buy ? fminf(cap, limit) : fmaxf(cap, limit);

    float rem = qty, filled = 0; double cost = 0;
    float L = lvl_size(a), st = lvl_step(a);
    int guard = 0;
    while (rem > 0 && guard++ < 64) {
        float touch = buy ? ask_of(a) : bid_of(a);
        if (buy ? touch > cap * 1.000001f : touch < cap * 0.999999f) {
            /* MM is through our cap; only resting orders could still fill */
        }
        Order *r = best_resting(ai, !buy, who, cap);
        if (r && (buy ? r->price <= touch * 1.000001f : r->price >= touch * 0.999999f)) {
            float x = fminf(rem, r->qty);
            /* counterparty must still be able to deliver / pay */
            float cl = position_limit(r->owner, ai, r->side);
            if (r->side == SIDE_BUY || r->side == SIDE_SHORT) {
                float af = afford_at(r->owner, ai, r->side, r->price);
                if (af < cl) cl = af;
            }
            if (x > cl) x = qty_round(r->owner, ai, r->side, cl);
            float aff = afford_at(who, ai, side, r->price);
            if (x > aff) x = lot_round(a, aff);
            if (x <= 0) {
                if (cl <= 0) { r->active = 0; continue; }   /* stale order */
                break;
            }
            float px = r->price;
            float pnl = 0;
            if (is_acct(who)) pnl = settle_acct(who, ai, buy ? x : -x, px);
            else a->retail_pos += buy ? x : -x;
            float rp = settle_acct(r->owner, ai, buy ? -x : x, px);
            record_trade(ai, x, px);
            add_tape(who, ai, side, x, px);
            if (who == OWNER_PLAYER) log_player(ai, side, 0, x, px, pnl);
            if (r->owner == OWNER_PLAYER) log_player(ai, r->side, 0, x, px, rp);
            r->qty -= x;
            on_order_fill(r, x, px);
            rem -= x; filled += x; cost += (double)x * px;
            continue;
        }
        /* walk the market maker up to the next resting order or our cap */
        float stop_px = r ? r->price : cap;
        float room = buy ? (stop_px / touch - 1) : (1 - stop_px / touch);
        float qroom = room > 0 ? room / st * L : 0;
        if (a->stable) qroom = 1e30f;
        float x = fminf(rem, qroom);
        if (!r && x <= 0) break;
        if (x <= 0) continue;  /* r is at the touch now; loop takes it */
        float avg = buy ? touch * (1 + st * x / (2 * L)) : touch * (1 - st * x / (2 * L));
        if (a->stable) avg = touch;
        float aff = afford_at(who, ai, side, avg);
        if (x > aff) {
            x = lot_round(a, aff * 0.999f);
            if (x <= 0) break;
            avg = buy ? touch * (1 + st * x / (2 * L)) : touch * (1 - st * x / (2 * L));
        }
        x = qty_round(who, ai, side, x);
        if (x <= 0) { if (!r) break; x = fminf(rem, a->crypto ? 0.0001f : 1); }
        avg = tick_round(a, avg);
        float pnl = 0;
        if (is_acct(who)) pnl = settle_acct(who, ai, buy ? x : -x, avg);
        else a->retail_pos += buy ? x : -x;
        a->mm_inv += buy ? -x : x;
        a->mm_recent += buy ? -x : x;
        /* the touch moves through the levels we consumed; half of it decays next hour */
        if (!a->stable) {
            float imp = st * x / L;
            if (imp > MAX_SLIP) imp = MAX_SLIP;
            float lg = buy ? imp : -imp;
            a->mid *= expf(lg);
            a->tmp_imp += lg * 0.5f;
        }
        a->flow += buy ? x : -x;
        record_trade(ai, x, avg);
        if (who != OWNER_RETAIL) add_tape(who, ai, side, x, avg);
        if (who == OWNER_PLAYER) log_player(ai, side, 0, x, avg, pnl);
        rem -= x; filled += x; cost += (double)x * avg;
        if (!r && x < 1e-9f) break;
    }
    if (avg_out && filled > 0) *avg_out = (float)(cost / filled);
    return filled;
}

/* ---------- orders ---------- */
Order *find_order(uint32_t id) {
    for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].id == id) return &G.ord[i];
    return NULL;
}

int cancel_order(uint32_t id) {
    Order *o = find_order(id);
    if (!o) return 0;
    o->active = 0;
    return 1;
}

int cancel_matching(int owner, int asset) {
    int n = 0;
    for (int i = 0; i < MAX_ORDERS; i++) {
        Order *o = &G.ord[i];
        if (o->active && o->owner == owner && (asset < 0 || o->asset == asset)) { o->active = 0; n++; }
    }
    return n;
}

static Order *alloc_order(void) {
    for (int i = 0; i < MAX_ORDERS; i++) if (!G.ord[i].active) return &G.ord[i];
    return NULL;
}

static const char *SIDE_WORD[] = { "Bought", "Sold", "Shorted", "Covered" };

static void fill_msg(int ai, int side, float q, float px) {
    char qs[16], ps[16];
    fmt_qty(qs, &G.a[ai], q); fmt_price(ps, px);
    snprintf(EV.msg, sizeof EV.msg, "%s %s %s @ %s", SIDE_WORD[side], qs, G.a[ai].tk, ps);
}

static void place_bracket(const Order *parent, float q) {
    if (parent->sl <= 0 && parent->tp <= 0) return;
    int exit_side = (parent->side == SIDE_BUY) ? SIDE_SELL : SIDE_COVER;
    Order sl = {0}, tp = {0};
    Order *ps = NULL, *pt = NULL;
    if (parent->sl > 0 && (ps = alloc_order())) {
        sl.active = 1; sl.owner = parent->owner; sl.asset = parent->asset; sl.side = exit_side;
        sl.type = OT_STOP; sl.gtc = 1; sl.qty = q; sl.stop = parent->sl; sl.day = G.day; sl.id = G.next_oid++;
        *ps = sl;
    }
    if (parent->tp > 0 && (pt = alloc_order())) {
        tp.active = 1; tp.owner = parent->owner; tp.asset = parent->asset; tp.side = exit_side;
        tp.type = OT_LIMIT; tp.gtc = 1; tp.qty = q; tp.price = parent->tp; tp.day = G.day; tp.id = G.next_oid++;
        *pt = tp;
    }
    if (ps && pt) { ps->oco = pt->id; pt->oco = ps->id; }
}

static void on_order_fill(Order *o, float q, float px) {
    if (o->owner == OWNER_PLAYER) {
        fill_msg(o->asset, o->side, q, px);
        game_sfx(o->type == OT_LIMIT ? SFX_FILL : SFX_ALERT);
    }
    if (o->oco) { cancel_order(o->oco); o->oco = 0; }
    place_bracket(o, q);
    if (o->qty <= (G.a[o->asset].crypto ? 1e-5f : 0.5f)) o->active = 0;
}

/* ---------- admin undo: the state before the player's last trade ----------
 * A trade touches one asset (or none, for options), so only that asset's
 * books are kept, with the player's account. */
static struct {
    int valid, day, ai;
    Account acc;
    OptPos opt[MAX_OPTS];
    double pos, mm_inv, retail, short_int;
    float avg;
    uint32_t next_oid;
} undo;

void undo_snapshot(int ai) {
    undo.valid = 1; undo.day = G.day; undo.ai = ai;
    undo.acc = G.acc[0];
    memcpy(undo.opt, G.opt, sizeof undo.opt);
    if (ai >= 0 && ai < G.nassets) {
        const Asset *a = &G.a[ai];
        undo.pos = G.ppos[ai]; undo.avg = G.pavg[ai];
        undo.mm_inv = a->mm_inv; undo.retail = a->retail_pos; undo.short_int = a->short_int;
    }
    undo.next_oid = G.next_oid;
}

void undo_reset(void) { undo.valid = 0; }

int admin_undo(void) {
    if (!undo.valid) return 0;
    G.acc[0] = undo.acc;
    memcpy(G.opt, undo.opt, sizeof undo.opt);
    if (undo.ai >= 0 && undo.ai < G.nassets) {
        Asset *a = &G.a[undo.ai];
        G.ppos[undo.ai] = undo.pos; G.pavg[undo.ai] = undo.avg;
        a->mm_inv = undo.mm_inv; a->retail_pos = undo.retail; a->short_int = undo.short_int;
    }
    /* orders placed since then go too */
    for (int i = 0; i < MAX_ORDERS; i++)
        if (G.ord[i].active && G.ord[i].owner == OWNER_PLAYER && G.ord[i].id >= undo.next_oid) G.ord[i].active = 0;
    undo.valid = 0;
    return 1;
}

uint32_t place_order(const Order *in, char *err, int errlen) {
    Order o = *in;
    Asset *a = &G.a[o.asset];
    err[0] = 0;
    if (o.asset >= G.nassets) { snprintf(err, errlen, "Unknown asset"); return 0; }
    if (a->delisted) { snprintf(err, errlen, "%s is no longer listed", a->tk); return 0; }
    if (a->halted) { snprintf(err, errlen, "%s is halted: orders rejected", a->tk); return 0; }
    o.qty = qty_round(o.owner, o.asset, o.side, o.qty);
    if (o.qty <= 0) { snprintf(err, errlen, "Quantity must be positive"); return 0; }
    if (o.owner == OWNER_PLAYER) {
        undo_snapshot(o.asset);
        bool opening = o.side == SIDE_BUY || o.side == SIDE_SHORT;
        if (a->crypto && !CFG.f_crypto && opening) { snprintf(err, errlen, "Crypto is turned off in Settings"); return 0; }
        if (a->etf && !CFG.f_etfs && opening) { snprintf(err, errlen, "Index funds are turned off in Settings"); return 0; }
        if (a->bond && !CFG.f_bonds && opening) { snprintf(err, errlen, "Bonds are turned off in Settings"); return 0; }
        if (o.side == SIDE_SHORT && !CFG.f_short) { snprintf(err, errlen, "Short selling is turned off in Settings"); return 0; }
        const char *no = o.side == SIDE_SHORT ? scn_forbids(R_SHORT) : NULL;
        if (!no && a->crypto && !a->stable && opening) no = scn_forbids(R_CRYPTO);
        if (no) { snprintf(err, errlen, "%s", no); return 0; }
        if (!CFG.f_advorders && (o.type == OT_STOP || o.type == OT_TRAIL || o.type == OT_TWAP)) {
            snprintf(err, errlen, "Stop/trailing/TWAP orders are off in Settings"); return 0;
        }
        if (!CFG.f_advorders) o.sl = o.tp = 0;
    }
    bool buy = (o.side == SIDE_BUY || o.side == SIDE_COVER);
    float lim = position_limit(o.owner, o.asset, o.side);
    if (o.side == SIDE_SELL || o.side == SIDE_COVER) {
        float pend = (o.type == OT_STOP || o.type == OT_TRAIL) ? 0 : pending_qty(o.owner, o.asset, o.side);
        lim -= pend;
        if (lim <= 0) {
            snprintf(err, errlen, o.side == SIDE_SELL ? (pos_of(o.owner, o.asset) > 0 ? "Already in open sell orders" : "You don't hold %s (use short)")
                                                      : (pos_of(o.owner, o.asset) < 0 ? "Already in open cover orders" : "No short in %s to cover"), a->tk);
            return 0;
        }
        if (o.qty > lim) o.qty = qty_round(o.owner, o.asset, o.side, lim);
    } else if (lim <= 0) {
        snprintf(err, errlen, o.side == SIDE_SHORT ? "Sell your %s long before shorting" : "Cover your %s short first", a->tk);
        return 0;
    }
    if (o.side == SIDE_BUY || o.side == SIDE_SHORT) {
        float px = o.type == OT_LIMIT ? o.price : (buy ? ask_of(a) : bid_of(a));
        float aff = afford_at(o.owner, o.asset, o.side, px);
        if (o.type == OT_MARKET || o.type == OT_TWAP) aff = max_affordable(o.owner, o.asset, o.side);
        if (aff < o.qty * 0.999f) {
            if (o.owner == OWNER_PLAYER) {
                char m[16]; fmt_money(m, free_cash(o.owner));
                snprintf(err, errlen, "Not enough buying power (%s free)", m);
                return 0;
            }
            o.qty = lot_round(a, aff);
            if (o.qty <= 0) { snprintf(err, errlen, "No cash"); return 0; }
        }
    }
    if (o.type == OT_LIMIT && o.price <= 0) { snprintf(err, errlen, "Limit needs a price"); return 0; }
    if (o.type == OT_STOP && o.stop <= 0) { snprintf(err, errlen, "Stop needs a trigger price"); return 0; }
    if (o.type == OT_TRAIL && (o.trail <= 0 || o.trail >= 0.9f)) { snprintf(err, errlen, "Trail must be 0.1%%..90%%"); return 0; }
    if (o.type == OT_TWAP && (o.twap_n < 2 || o.twap_n > 35)) { snprintf(err, errlen, "TWAP needs 2..35 slices"); return 0; }
    o.price = o.price > 0 ? tick_round(a, o.price) : 0;
    o.day = G.day;
    if (o.type == OT_STOP || o.type == OT_TRAIL) o.gtc = 1;   /* protective orders stay until cancelled */

    if (o.type == OT_MARKET) {
        float avg;
        float f = execute(o.owner, o.asset, o.side, o.qty, 0, &avg);
        if (f <= 0) { snprintf(err, errlen, "No fill (price limit or cash)"); return 0; }
        o.qty = f;
        if (o.owner == OWNER_PLAYER) {
            fill_msg(o.asset, o.side, f, avg);
            game_sfx(buy ? SFX_BUY : SFX_SELL);
            snprintf(err, errlen, "%s", EV.msg);
            if (f < lot_round(a, in->qty) * 0.999f) strncat(err, " (partial)", errlen - strlen(err) - 1);
        }
        place_bracket(&o, f);
        return 1;
    }
    Order *slot = alloc_order();
    if (!slot) { snprintf(err, errlen, "Order book full"); return 0; }
    o.active = 1;
    o.id = G.next_oid++;
    if (o.type == OT_TWAP) { o.twap_left = o.twap_n; o.gtc = 1; }
    if (o.type == OT_TRAIL) o.ref = a->price;
    *slot = o;
    /* a limit that is already marketable trades right away */
    if (o.type == OT_LIMIT) {
        bool can = buy ? ask_of(a) <= o.price : bid_of(a) >= o.price;
        if (can) {
            float avg; float f = execute(o.owner, o.asset, o.side, slot->qty, o.price, &avg);
            if (f > 0) { slot->qty -= f; on_order_fill(slot, f, avg); }
        }
    }
    if (o.owner == OWNER_PLAYER) {
        if (!slot->active) snprintf(err, errlen, "%s", EV.msg);
        else snprintf(err, errlen, "Order #%lu working", (unsigned long)o.id);
    }
    return slot->active ? o.id : 1;
}

void process_orders(void) {
    for (int i = 0; i < MAX_ORDERS; i++) {
        Order *o = &G.ord[i];
        if (!o->active) continue;
        Asset *a = &G.a[o->asset];
        if (a->halted) continue;
        bool buy = (o->side == SIDE_BUY || o->side == SIDE_COVER);
        float avg = 0, f = 0;
        switch (o->type) {
            case OT_LIMIT: {
                bool can = buy ? ask_of(a) <= o->price : bid_of(a) >= o->price;
                if (!can) break;
                f = execute(o->owner, o->asset, o->side, o->qty, o->price, &avg);
                if (f > 0) { o->qty -= f; on_order_fill(o, f, avg); }
                else if (position_limit(o->owner, o->asset, o->side) <= 0) o->active = 0;
                break;
            }
            case OT_TRAIL:
                if (buy) { if (a->price < o->ref) o->ref = a->price; o->stop = o->ref * (1 + o->trail); }
                else     { if (a->price > o->ref) o->ref = a->price; o->stop = o->ref * (1 - o->trail); }
                /* fallthrough */
            case OT_STOP: {
                bool hit = buy ? a->price >= o->stop : a->price <= o->stop;
                if (!hit) break;
                f = execute(o->owner, o->asset, o->side, o->qty, 0, &avg);
                o->active = 0;
                if (o->oco) { cancel_order(o->oco); o->oco = 0; }
                if (o->owner == OWNER_PLAYER) {
                    char qs[16], ps[16];
                    fmt_qty(qs, a, f); fmt_price(ps, avg);
                    if (f > 0) snprintf(EV.msg, sizeof EV.msg, "%s %s fired: %s %s %s @ %s",
                                        o->type == OT_TRAIL ? "Trailing stop" : "Stop", a->tk,
                                        SIDE_WORD[o->side], qs, a->tk, ps);
                    else snprintf(EV.msg, sizeof EV.msg, "Stop on %s fired but did not fill", a->tk);
                    EV.flags |= EV_PAUSE;
                }
                break;
            }
            case OT_TWAP: {
                float slice = o->qty / (o->twap_left ? o->twap_left : 1);
                if (slice < (a->crypto ? 0.0001f : 1)) slice = o->qty;
                f = execute(o->owner, o->asset, o->side, slice, 0, &avg);
                o->qty -= f;
                if (o->twap_left) o->twap_left--;
                if (f > 0 && o->owner == OWNER_PLAYER) fill_msg(o->asset, o->side, f, avg);
                if (o->twap_left == 0 || lot_round(a, o->qty) <= 0) {
                    if (f > 0) place_bracket(o, o->twap_n ? f : f);
                    o->active = 0;
                }
                break;
            }
            default: o->active = 0;
        }
    }
}

void margin_check(int who) {
    if (who == OWNER_PLAYER) bank_check();
    if (who == OWNER_PLAYER && G.nomargin) return;
    double sv = short_value(who);
    if (sv <= 0) return;
    double eq = equity_of(who);
    if (eq >= MARGIN_CALL * sv) return;
    /* forced buy-in, largest shorts first, until back above 45% */
    for (int guard = 0; guard < G.nassets && eq < 0.45 * sv && sv > 0; guard++) {
        int worst = -1; double wv = 0;
        for (int i = 0; i < G.nassets; i++) {
            double v = pos_of(who, i) < 0 ? -pos_of(who, i) * G.a[i].price : 0;
            if (v > wv && !G.a[i].halted) { wv = v; worst = i; }
        }
        if (worst < 0) break;
        float avg;
        float q = (float)-pos_of(who, worst);
        cancel_matching(who, worst);
        float f = execute(who, worst, SIDE_COVER, q, 0, &avg);
        if (who == OWNER_PLAYER) {
            char qs[16], ps[16]; fmt_qty(qs, &G.a[worst], f); fmt_price(ps, avg);
            snprintf(EV.msg, sizeof EV.msg, "MARGIN CALL: bought in %s %s @ %s", qs, G.a[worst].tk, ps);
            EV.flags |= EV_PAUSE;
            add_news(worst, -1, "Margin call: your %s short was bought in", G.a[worst].tk);
        }
        if (f <= 0) break;
        sv = short_value(who); eq = equity_of(who);
    }
}
