/* Trade review: every round trip (from flat, to flat again, or until the
 * position flips side) becomes one trade with its profit, return and how
 * long it was held. Kept: totals, the five best and worst, and the five
 * most recent. Futures and currency positions count too. */
#include <math.h>
#include <string.h>
#include "game.h"

void review_reset(void) {
    for (int i = 0; i < REV_SLOTS; i++) { G.rv_open[i] = -1; G.rv_pnl[i] = G.rv_cost[i] = 0; }
    G.rv_n = G.rv_wins = 0;
    G.rv_won = G.rv_lost = G.rv_hours = 0;
    memset(G.rv_best, 0, sizeof G.rv_best);
    memset(G.rv_worst, 0, sizeof G.rv_worst);
    memset(G.rv_recent, 0, sizeof G.rv_recent);
}

static int32_t now_h(void) { return G.day * HOURS_PER_DAY + G.hour; }

/* keep list sorted: best first (dir 1) or worst first (dir -1) */
static void rank(RevTrade *l, const RevTrade *t, int dir) {
    for (int k = 0; k < REV_TOP; k++) {
        if (!l[k].tk[0] || (t->pnl - l[k].pnl) * dir > 0) {
            memmove(&l[k + 1], &l[k], (REV_TOP - 1 - k) * sizeof *l);
            l[k] = *t;
            return;
        }
    }
}

static void finish(int slot, const char *tk, int side) {
    RevTrade t;
    memset(&t, 0, sizeof t);
    strncpy(t.tk, tk, sizeof t.tk - 1);
    t.t_open = G.rv_open[slot] >= 0 ? G.rv_open[slot] : now_h();
    t.t_close = now_h();
    t.pnl = G.rv_pnl[slot];
    t.pct = G.rv_cost[slot] > 0 ? t.pnl / G.rv_cost[slot] : 0;
    t.side = (int8_t)side;
    G.rv_n++;
    if (t.pnl > 0) { G.rv_wins++; G.rv_won += t.pnl; } else G.rv_lost -= t.pnl;
    G.rv_hours += t.t_close - t.t_open;
    if (t.pnl > 0) rank(G.rv_best, &t, 1);
    if (t.pnl < 0) rank(G.rv_worst, &t, -1);
    memmove(&G.rv_recent[1], &G.rv_recent[0], (REV_TOP - 1) * sizeof t);
    G.rv_recent[0] = t;
    G.rv_open[slot] = -1; G.rv_pnl[slot] = G.rv_cost[slot] = 0;
}

void review_fill(int slot, const char *tk, double old, double nw, float pnl, double expo) {
    if (slot < 0 || slot >= REV_SLOTS) return;
    if (old == 0 || G.rv_open[slot] < 0) {
        if (old == 0) { G.rv_open[slot] = now_h(); G.rv_pnl[slot] = 0; G.rv_cost[slot] = 0; }
        else if (G.rv_open[slot] < 0) G.rv_open[slot] = now_h();   /* held from before the review began */
    }
    G.rv_pnl[slot] += pnl;
    if (old < 0 && slot < MAX_ASSETS) scn_short(pnl);
    if (expo > G.rv_cost[slot]) G.rv_cost[slot] = (float)expo;
    int flipped = old != 0 && nw != 0 && (old > 0) != (nw > 0);
    if (nw == 0 || flipped) {
        finish(slot, tk, old > 0 ? 1 : -1);
        if (flipped) { G.rv_open[slot] = now_h(); G.rv_cost[slot] = (float)expo; }
    }
}
