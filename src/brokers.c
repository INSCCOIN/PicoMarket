/* AI brokers: each runs one strategy over stocks, crypto or both and trades
 * through the same order book as the player. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "game.h"

static float close_ago(const Asset *a, int k) {
    if (k <= 0) return a->price;
    if (k > G.hist_n) k = G.hist_n;
    int idx = (G.hist_pos - k + HIST * 4) % HIST;
    return bar_close(a, idx);
}

static float zret(const Asset *a, int days) {
    float c = close_ago(a, days);
    if (c <= 0) return 0;
    float r = logf(a->price / c);
    return r / (a->vol * sqrtf(days / (float)DAYS_PER_YEAR) + 1e-6f);
}

static bool in_universe(const Account *b, const Asset *a) {
    if (a->stable || a->delisted) return false;
    if (a->etf) return b->uni != UNI_CRYPTO && (b->strat != ST_INDEX || a->etf_sec == 255) && b->strat != ST_NEWS && b->strat != ST_WHALE;
    if (a->bond) return (b->strat == ST_INCOME || b->strat == ST_MACRO) && b->uni != UNI_CRYPTO;
    if (b->uni == UNI_STOCKS) return !a->crypto;
    if (b->uni == UNI_CRYPTO) return a->crypto;
    return true;
}

/* each fund has a lasting skill, 0..1: better estimates and the discipline to cut losers.
 * It comes from the fund's seed, so a fund that does well tends to keep doing well. */
static float skill_of(const Account *b) {
    return (hash32((uint32_t)(b->bias_seed * 1000) ^ 0x5C111u) & 0xFFFF) / 65535.0f;
}

static float noise_for(const Account *b, int i) {
    uint32_t h = hash32((uint32_t)(b->bias_seed * 1000) ^ (uint32_t)(i * 7919) ^ (uint32_t)((G.day / 20) * 104729));
    return (h & 0xFFFF) / 32768.0f - 1.0f;
}

static const float PHASE_DIR[NUM_PHASES] = { 0.5f, -0.3f, -1.0f, 0.4f, 1.0f };

static float base_signal(const Account *b, int i);

/* skilled funds also lean on what they understand best: value, and the drift after earnings */
static float signal(const Account *b, int i) {
    float s = base_signal(b, i);
    const Asset *a = &G.a[i];
    if (b->strat == ST_INDEX || b->strat == ST_WHALE || b->strat == ST_INCOME || a->bond) return s;
    float sk = skill_of(b);
    if (sk > 0.3f) {
        float v = clampf(logf(a->fair / a->price) * 3.0f, -1, 1);
        s += (sk - 0.3f) * 0.5f * v;
        if (!a->crypto && a->pead) s += (sk - 0.3f) * clampf(a->pead / 300.0f, -1, 1);
    }
    return clampf(s, -1, 1);
}

static float base_signal(const Account *b, int i) {
    const Asset *a = &G.a[i];
    if (a->bond) {
        if (b->strat == ST_INCOME) return clampf((bond_yield(a) - 0.03f) * 30.0f, 0, 1);
        float d = PHASE_DIR[G.m.phase];
        if (a->sector == SEC_B_HY) return clampf(d * 0.5f, -1, 1);
        if (a->sector == SEC_B_INFL) return clampf((G.m.infl - 0.025f) * 40.0f, -1, 1);   /* inflation worries */
        if (a->sector == SEC_B_BILL) return clampf(-d * 0.3f + 0.1f, -1, 1);             /* somewhere to wait */
        return clampf(-d * 0.6f + 0.2f, -1, 1);
    }
    switch (b->strat) {
        case ST_VALUE: {
            float est = a->fair * expf(0.15f * (1.6f - 1.4f * skill_of(b)) * noise_for(b, i));
            return clampf(logf(est / a->price) * 3.0f, -1, 1);
        }
        case ST_MOMENTUM: return clampf(zret(a, 20) * 0.5f, -1, 1);
        case ST_MEANREV:  return clampf(-zret(a, 5) * 0.5f, -1, 1);
        case ST_NEWS:     return a->last_news >= G.day - 2 ? clampf(a->news_sig * 12.0f, -1, 1) : 0;
        case ST_INCOME: {
            if (a->crypto || a->payout <= 0 || a->last_eps <= 0) return 0;
            float y = a->last_eps * 4 * a->payout / a->price;
            return clampf((y - 0.02f) * 40.0f, 0, 1) * (a->beta < 1 ? 1.0f : 0.5f);
        }
        case ST_MACRO:
            if (a->crypto) return G.m.c_sent;
            return clampf(a->cyc * PHASE_DIR[G.m.phase] + G.m.sentiment * 0.3f, -1, 1);
        case ST_HYPE: return clampf(zret(a, 10) * 0.5f + G.m.c_sent * 0.5f, -1, 1);
        case ST_WHALE: return (int)i == b->whale_target ? 1.0f : 0.0f;
        case ST_INDEX: return 1.0f;
    }
    return 0;
}

static void trade_toward(int w, int i, float target_val) {
    Account *b = &G.acc[w];
    Asset *a = &G.a[i];
    double eq = equity_of(w);
    float cur = pos_of(w, i) * a->price;
    float diff = target_val - cur;
    if (fabsf(diff) < eq * 0.01f) return;
    float clip = a->adv / HOURS_PER_DAY * (b->strat == ST_WHALE ? 0.25f : 0.08f);
    float q = fabsf(diff) * 0.35f / a->price;
    if (q > clip) q = clip;
    q = lot_round(a, q);
    if (q <= 0) return;
    int side;
    if (diff > 0) side = pos_of(w, i) < 0 ? SIDE_COVER : SIDE_BUY;
    else {
        if (pos_of(w, i) > 0) side = SIDE_SELL;
        else if (b->can_short) side = SIDE_SHORT;
        else return;
    }
    if (side == SIDE_COVER && q > -pos_of(w, i)) q = -pos_of(w, i);
    if (side == SIDE_SELL && q > pos_of(w, i)) q = pos_of(w, i);
    cancel_matching(w, i);
    if (rnd_f() < 0.4f && b->strat != ST_WHALE) {
        Order o = {0};
        o.owner = w; o.asset = i; o.side = side; o.type = OT_LIMIT; o.qty = q;
        bool buy = side == SIDE_BUY || side == SIDE_COVER;
        o.price = buy ? bid_of(a) * (1 - rnd_f() * a->spread) : ask_of(a) * (1 + rnd_f() * a->spread);
        char err[48];
        place_order(&o, err, sizeof err);
    } else {
        float avg;
        execute(w, i, side, q, 0, &avg);
    }
}

void brokers_tick(void) {
    for (int w = 1; w <= G.nbrokers; w++) {
        Account *b = &G.acc[w];
        if (!b->active || rnd_f() > b->act_p) continue;
        double eq = equity_of(w);
        if (eq <= 0) continue;
        int tries = b->strat == ST_INDEX ? 2 : 3;
        for (int t = 0; t < tries; t++) {
            int i;
            if (b->strat == ST_WHALE && b->whale_target >= 0 && t == 0) i = b->whale_target;
            else {
                /* also revisit holdings so exits happen */
                i = rnd_int(G.nassets);
                if (t == 2) for (int k = 0; k < 6; k++) { int j = rnd_int(G.nassets); if (pos_of(w, j) != 0) { i = j; break; } }
            }
            const Asset *a = &G.a[i];
            if (a->halted) continue;
            if (!in_universe(b, a)) { if (pos_of(w, i) != 0) trade_toward(w, i, 0); continue; }
            float s = signal(b, i);
            if (s < 0 && !b->can_short) s = 0;
            float tv;
            /* skilled funds cut a position that has gone badly against them */
            float sk = skill_of(b);
            if (pos_of(w, i) != 0 && avg_of(w, i) > 0 && sk > 0.4f && b->strat != ST_INDEX) {
                float loss = (a->price / avg_of(w, i) - 1) * (pos_of(w, i) > 0 ? 1 : -1);
                if (loss < -(0.10f + 0.20f * (1 - sk))) { trade_toward(w, i, 0); continue; }
            }
            if (b->strat == ST_INDEX) {
                int n = 0; for (int k = 0; k < G.nassets; k++) if (in_universe(b, &G.a[k])) n++;
                tv = (float)(eq * 0.95 / (n ? n : 1));
            } else tv = (float)(s * b->risk * eq);
            trade_toward(w, i, tv);
        }
    }
}

static const char *FIRM_NEW_A[] = { "Fresh", "New", "Dawn", "Spark", "Pioneer", "Kite" };

void broker_liquidate(int w) {
    Account *b = &G.acc[w];
    cancel_matching(w, -1);
    for (int i = 0; i < G.nassets; i++) {
        float avg;
        if (pos_of(w, i) > 0) execute(w, i, SIDE_SELL, pos_of(w, i), 0, &avg);
        else if (pos_of(w, i) < 0) execute(w, i, SIDE_COVER, -pos_of(w, i), 0, &avg);
    }
    /* forced exit may fail if halted; drop remaining positions at market value */
    for (int i = 0; i < G.nassets; i++) if (pos_of(w, i) != 0) {
        G.a[i].mm_inv += pos_of(w, i);
        if (pos_of(w, i) < 0) G.a[i].short_int += pos_of(w, i);
        b->cash += pos_of(w, i) * G.a[i].price;
        pos_put(w, i, 0, 0);
    }
}

/* every quarter money follows performance: savers move cash from the laggards to the leaders */
static void fund_flows(void) {
    float r[MAX_ACCTS], tmp[MAX_ACCTS]; int n = 0;
    for (int w = 1; w <= G.nbrokers; w++) {
        const Account *b = &G.acc[w];
        r[w] = b->active && b->start > 0 ? (float)(equity_of(w) / b->start - 1) : 0;
        if (b->active && b->strat != ST_INDEX) tmp[n++] = r[w];
    }
    if (n < 4) return;
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && tmp[j - 1] > tmp[j]; j--) { float t = tmp[j]; tmp[j] = tmp[j - 1]; tmp[j - 1] = t; }
    float lo = tmp[n / 4], hi = tmp[(3 * n) / 4];
    for (int w = 1; w <= G.nbrokers; w++) {
        Account *b = &G.acc[w];
        if (!b->active || b->strat == ST_INDEX) continue;
        double eq = equity_of(w);
        if (eq <= 0) continue;
        double flow = r[w] >= hi ? eq * 0.05 : r[w] <= lo ? -eq * 0.04 : 0;
        if (flow < 0 && free_cash(w) < -flow) flow = -(free_cash(w) > 0 ? free_cash(w) : 0);
        if (flow == 0) continue;
        b->cash += flow;
        b->start *= (eq + flow) / eq;              /* new money is not a return */
        b->eq_prev += flow;
    }
}

void brokers_daily(void) {
    if (G.day > 0 && G.day % EARN_PERIOD == 0) fund_flows();
    for (int w = 1; w <= G.nbrokers; w++) {
        Account *b = &G.acc[w];
        if (!b->active) continue;
        double eq = equity_of(w);
        b->eq_prev = eq;
        if (b->strat == ST_WHALE) {
            if (b->whale_target < 0 || --b->whale_days <= 0) {
                if (b->whale_target >= 0) { b->whale_target = -1; b->whale_days = 10 + rnd_int(20); }
                else {
                    int best = -1; float bg = 0.05f;
                    for (int i = 0; i < G.nassets; i++) {
                        if (!in_universe(b, &G.a[i])) continue;
                        float g = logf(G.a[i].fair / G.a[i].price) + 0.05f * (1.6f - 1.4f * skill_of(b)) * noise_for(b, i);
                        if (g > bg) { bg = g; best = i; }
                    }
                    if (best >= 0) {
                        b->whale_target = best; b->whale_days = 40 + rnd_int(80);
                        if (rnd_f() < 0.5f) add_news(best, 1, "Filing: %s builds a stake in %s", b->name, G.a[best].tk);
                    }
                }
            }
        }
        /* a fund that has lost 85% closes and is replaced */
        if (eq < b->start * 0.15) {
            char old[22]; strcpy(old, b->name);
            broker_liquidate(w);
            broker_init(b, rnd_int(NUM_STRATS));
            add_news(NO_ASSET, -1, "%s shuts down after heavy losses", old);
            snprintf(b->name, sizeof b->name, "%s %s Fund", FIRM_NEW_A[rnd_int(6)], strat_name(b->strat));
        }
    }
}
