/* Profit tax (off unless turned on in Settings > Tax).
 *
 * Realized gains are taxed at the short-term rate, or at the long-term rate
 * once the position was held for the set number of trading days (0 turns
 * the long-term rate off). Losses are kept and offset later gains.
 *
 * Pay "on each sale": tax comes out of cash as each profitable trade
 * closes. Pay "once a year": gains and losses add up over the year and one
 * bill is paid at the year's last close; a net loss carries forward.
 * Dividends and cash interest can be taxed too, at the short-term rate,
 * withheld as they are paid. */
#include <math.h>
#include <stdio.h>
#include "game.h"
#include "settings.h"

static int32_t now_h(void) { return G.day * HOURS_PER_DAY + G.hour; }

static int is_long(int slot) {
    if (CFG.tax_lt_days <= 0 || slot < 0 || slot >= REV_SLOTS || G.rv_open[slot] < 0) return 0;
    return (now_h() - G.rv_open[slot]) / HOURS_PER_DAY >= CFG.tax_lt_days;
}

static void pay(double tax, int ai, const char *why) {
    if (tax <= 0.005) return;
    G.acc[0].cash -= tax;
    G.tax_paid += tax;
    G.tax_year_paid += tax;
    if (why) log_player(ai, SIDE_SELL, 10, 0, (float)tax, (float)-tax);   /* kind 10: tax; interest is too small to log daily */
}

/* call before the round trip is closed in the review, so the holding time is known */
void tax_gain(int slot, int ai, double pnl) {
    if (!CFG.f_tax || pnl == 0) return;
    int lt = is_long(slot);
    double r = (lt ? CFG.tax_lt_rate : CFG.tax_rate) / 100.0;
    if (CFG.tax_when == 1) {                  /* add to the year's bill */
        if (lt) G.tax_lt_year += pnl; else G.tax_st_year += pnl;
        return;
    }
    if (pnl < 0) { G.tax_carry += -pnl; return; }
    double off = fmin(G.tax_carry, pnl);
    G.tax_carry -= off;
    pay((pnl - off) * r, ai, "gain");
}

void tax_income(int ai, double amt) {
    if (!CFG.f_tax || !CFG.tax_income || amt <= 0) return;
    pay(amt * CFG.tax_rate / 100.0, ai, ai == NO_ASSET ? NULL : "income");
}

/* what this year's bill would be if the year ended now */
double tax_due(void) {
    if (!CFG.f_tax || CFG.tax_when != 1) return 0;
    double st = G.tax_st_year, lt = G.tax_lt_year;
    if (st < 0) { lt += st; st = 0; }
    if (lt < 0) { st += lt; lt = 0; }
    double c = G.tax_carry;
    double o = fmin(c, st); st -= o; c -= o;
    o = fmin(c, lt); lt -= o;
    if (st < 0) st = 0;
    if (lt < 0) lt = 0;
    return st * CFG.tax_rate / 100.0 + lt * CFG.tax_lt_rate / 100.0;
}

/* at the close of the year's last trading day */
void tax_year_end(void) {
    if (CFG.f_tax && CFG.tax_when == 1) {
        double net = G.tax_st_year + G.tax_lt_year;
        double bill = tax_due();
        if (net < 0) G.tax_carry += -net;
        else G.tax_carry = fmax(0, G.tax_carry - net);
        if (bill > 0.005) {
            pay(bill, NO_ASSET, "year");
            char m[24]; fmt_money(m, bill);
            add_news(NO_ASSET, -1, "Tax bill for the year: %s paid", m);
            snprintf(EV.msg, sizeof EV.msg, "Year-end tax bill: %s paid", m);
            EV.flags |= EV_PAUSE;
        } else if (net != 0) add_news(NO_ASSET, 0, "No tax due this year");
    }
    G.tax_st_year = G.tax_lt_year = 0;
    G.tax_year_paid = 0;
}
