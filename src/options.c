/* Stock options for the player: buy calls and puts, sell them back, or hold
 * them to expiry. One contract covers OPT_MULT shares. Expiries come every
 * OPT_CYCLE trading days; at the close on expiry day options in the money
 * are settled in cash at their intrinsic value and the rest expire
 * worthless. The market maker quotes them from Black-Scholes using the
 * stock's volatility and the policy rate. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "game.h"
#include "settings.h"

#define OPT_FEE 0.65            /* per contract */

int opt_expiry(int k) {
    int first = G.day + (OPT_CYCLE - 1 - G.day % OPT_CYCLE);
    return first + k * OPT_CYCLE;
}

static float strike_step(float p) {
    static const float steps[] = { 0.1f, 0.25f, 0.5f, 1, 2.5f, 5, 10, 25, 50, 100, 250, 500, 1000 };
    float want = p * 0.05f;
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; i++) if (steps[i] >= want) return steps[i];
    return 1000;
}

float opt_strike(int ai, int k) {
    float p = G.a[ai].mid, st = strike_step(p);
    float atm = roundf(p / st) * st;
    float s = atm + k * st;
    while (s <= 0) s += st;
    return s;
}

static float ncdf(float x) { return 0.5f * erfcf(-x * 0.70710678f); }

float opt_theo(int ai, int call, float strike, int expiry) {
    const Asset *a = &G.a[ai];
    float S = a->mid, K = strike;
    float t = ((float)(expiry - G.day) + (float)(HOURS_PER_DAY - G.hour) / HOURS_PER_DAY) / DAYS_PER_YEAR;
    if (t < 1e-4f) t = 1e-4f;
    float sig = a->vol * (a->distress ? 1.8f : 1.0f);
    if (sig < 0.05f) sig = 0.05f;
    float r = G.m.rate, st = sig * sqrtf(t);
    float d1 = (logf(S / K) + (r + 0.5f * sig * sig) * t) / st, d2 = d1 - st;
    float disc = expf(-r * t);
    float v = call ? S * ncdf(d1) - K * disc * ncdf(d2) : K * disc * ncdf(-d2) - S * ncdf(-d1);
    float intrinsic = call ? S - K : K - S;
    if (v < intrinsic) v = intrinsic;
    return v > 0 ? v : 0;
}

static float half_spread(float theo) { return theo * 0.03f + 0.02f; }

float opt_bid(int ai, int call, float strike, int expiry) {
    float th = opt_theo(ai, call, strike, expiry);
    float b = floorf((th - half_spread(th)) * 100) / 100;
    return b > 0 ? b : 0;
}

float opt_ask(int ai, int call, float strike, int expiry) {
    float th = opt_theo(ai, call, strike, expiry);
    float a = ceilf((th + half_spread(th)) * 100) / 100;
    return a >= 0.01f ? a : 0.01f;
}

int opt_count(void) {
    int n = 0;
    for (int i = 0; i < MAX_OPTS; i++) n += G.opt[i].active;
    return n;
}

double opt_value(void) {
    double v = 0;
    for (int i = 0; i < MAX_OPTS; i++) {
        const OptPos *o = &G.opt[i];
        if (!o->active) continue;
        v += (double)opt_bid(o->asset, o->call, o->strike, o->expiry) * o->qty * OPT_MULT;
    }
    return v;
}

static double fee_for(float qty) {
    if (G.freetrade || CFG.fees == FEE_NONE) return 0;
    return CFG.fees == FEE_FLAT ? 5.0 : OPT_FEE * qty;
}
double opt_fee(float qty) { return fee_for(qty); }

int opt_buy(int ai, int call, float strike, int expiry, float qty, char *err, int errlen) {
    const Asset *a = &G.a[ai];
    qty = floorf(qty);
    if (!CFG.f_options) { snprintf(err, errlen, "Options are turned off in Settings"); return 0; }
    if (scn_forbids(R_OPTS)) { snprintf(err, errlen, "%s", scn_forbids(R_OPTS)); return 0; }
    if (ai < 0 || ai >= G.nassets || !is_stock(a)) { snprintf(err, errlen, "Options trade on stocks only"); return 0; }
    if (a->halted || a->delisted) { snprintf(err, errlen, "%s is halted", a->tk); return 0; }
    if (qty < 1) { snprintf(err, errlen, "Buy at least 1 contract"); return 0; }
    if (expiry < G.day) { snprintf(err, errlen, "That expiry has passed"); return 0; }
    float px = opt_ask(ai, call, strike, expiry);
    undo_snapshot(-1);
    double cost = (double)px * qty * OPT_MULT + fee_for(qty);
    if (cost > free_cash(0)) {
        char m[24]; fmt_money(m, cost);
        snprintf(err, errlen, "Not enough free cash (%s)", m);
        return 0;
    }
    OptPos *slot = NULL;
    for (int i = 0; i < MAX_OPTS; i++) {
        OptPos *o = &G.opt[i];
        if (o->active && o->asset == ai && o->call == call && o->expiry == expiry && fabsf(o->strike - strike) < 1e-4f) { slot = o; break; }
    }
    if (!slot) for (int i = 0; i < MAX_OPTS; i++) if (!G.opt[i].active) { slot = &G.opt[i]; memset(slot, 0, sizeof *slot); break; }
    if (!slot) { snprintf(err, errlen, "Too many option positions (max %d)", MAX_OPTS); return 0; }
    if (!slot->active) { slot->active = 1; slot->asset = (uint16_t)ai; slot->call = (uint8_t)call; slot->strike = strike; slot->expiry = (int16_t)expiry; }
    slot->cost = (slot->cost * slot->qty + px * qty) / (slot->qty + qty);
    slot->qty += qty;
    Account *me = &G.acc[0];
    me->cash -= cost; me->fees += fee_for(qty); me->trades++;
    log_player(ai, call ? SIDE_BUY : SIDE_SELL, 5, qty, px, 0);
    journal_option("buy", ai, call, strike, expiry, qty, px, (float)fee_for(qty), 0);
    char ks[16], ps[16]; fmt_price(ks, strike); fmt_price(ps, px);
    snprintf(EV.msg, sizeof EV.msg, "Bought %.0f %s %s %s @ %s", qty, a->tk, ks, call ? "CALL" : "PUT", ps);
    game_sfx(SFX_OPT_BUY);
    return 1;
}

static void close_part(OptPos *o, float qty, float px, int kind) {
    double gross = (double)px * qty * OPT_MULT;
    double fee = kind == 6 ? fee_for(qty) : 0;
    Account *me = &G.acc[0];
    float pnl = (float)(((double)px - o->cost) * qty * OPT_MULT - fee);
    me->cash += gross - fee; me->fees += fee; me->realized += pnl;
    tax_gain(-1, o->asset, pnl);
    if (kind == 6) me->trades++;
    log_player(o->asset, o->call ? SIDE_BUY : SIDE_SELL, kind, qty, px, pnl);
    journal_option(kind == 6 ? "sell" : "expire", o->asset, o->call, o->strike, o->expiry, qty, px, (float)fee, pnl);
    o->qty -= qty;
    if (o->qty < 0.5f) o->active = 0;
}

int opt_sell(int idx, float qty, char *err, int errlen) {
    if (idx < 0 || idx >= MAX_OPTS || !G.opt[idx].active) { snprintf(err, errlen, "No such option position"); return 0; }
    OptPos *o = &G.opt[idx];
    const Asset *a = &G.a[o->asset];
    if (a->halted) { snprintf(err, errlen, "%s is halted", a->tk); return 0; }
    qty = floorf(qty);
    if (qty > o->qty) qty = o->qty;
    if (qty < 1) { snprintf(err, errlen, "Sell at least 1 contract"); return 0; }
    float px = opt_bid(o->asset, o->call, o->strike, o->expiry);
    undo_snapshot(-1);
    char ks[16], ps[16]; fmt_price(ks, o->strike); fmt_price(ps, px);
    snprintf(EV.msg, sizeof EV.msg, "Sold %.0f %s %s %s @ %s", qty, a->tk, ks, o->call ? "CALL" : "PUT", ps);
    close_part(o, qty, px, 6);
    game_sfx(SFX_OPT_SELL);
    return 1;
}

static void settle(OptPos *o, float price) {
    float intr = o->call ? price - o->strike : o->strike - price;
    if (intr < 0) intr = 0;
    close_part(o, o->qty, intr, 7);
}

void opt_expire(void) {
    int n = 0; double paid = 0;
    for (int i = 0; i < MAX_OPTS; i++) {
        OptPos *o = &G.opt[i];
        if (!o->active || o->expiry > G.day) continue;
        float price = G.a[o->asset].price;
        float intr = o->call ? price - o->strike : o->strike - price;
        if (intr > 0) paid += (double)intr * o->qty * OPT_MULT;
        settle(o, price);
        n++;
    }
    if (n) {
        char m[24]; fmt_money(m, paid);
        snprintf(EV.msg, sizeof EV.msg, "%d option position%s expired: %s paid out", n, n > 1 ? "s" : "", m);
    }
}

void opt_settle_asset(int ai, float price) {
    for (int i = 0; i < MAX_OPTS; i++) {
        OptPos *o = &G.opt[i];
        if (o->active && o->asset == ai) settle(o, price);
    }
}

float opt_delta(int ai, int call, float strike, int expiry) {
    Asset *a = &G.a[ai];
    float m = a->mid, h = m * 0.01f;
    a->mid = m + h; float up = opt_theo(ai, call, strike, expiry);
    a->mid = m - h; float dn = opt_theo(ai, call, strike, expiry);
    a->mid = m;
    return (up - dn) / (2 * h);
}
