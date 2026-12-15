/* Scenarios and challenges.
 *
 * A scenario is one of five fixed starts: a world built from a fixed seed,
 * then bent into shape (an inverted yield curve, a crypto bubble, ...), with
 * one goal. A challenge is generated from a six-digit code: the code picks
 * the world seed, a goal, a time limit and sometimes a restriction, so the
 * same code gives everyone the same challenge.
 *
 * The goal lives in G.scn, so it is saved with the game. It is checked after
 * every close; once it is won or lost the UI shows the result. Results are
 * kept in PicoMarket/records.txt, unless admin commands were used. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "game.h"
#include "platform.h"
#include "settings.h"

Records REC;
#define REC_FILE "records.txt"

const char *const SCEN_NAME[NUM_SCEN] = {
    "Rate shock", "Crypto winter", "Bankrupt-or-bust", "Small account", "Beat the funds",
};

const char *const SCEN_DESC[NUM_SCEN][4] = {
    { "Inflation is running hot, the yield curve is",
      "inverted and the central bank is about to hike",
      "hard. Goal: after one year, be ahead of the",
      "index fund (MKT) while keeping 75% invested." },
    { "Crypto is at the top of a boom and 90% of your",
      "money is already in coins. A crash is coming.",
      "Goal: still have 70% of your starting money",
      "after one year." },
    { "Late in the cycle, a recession on the way, and",
      "eight companies drowning in debt. Goal: make",
      "profits on short sales worth 10% of your",
      "starting money within one year." },
    { "You start with $1,000. Goal: reach $100,000",
      "within two years. Anything goes.",
      "", "" },
    { "24 AI funds trade the same market. Goal: after",
      "one year, have a better return than all but",
      "two of them (top 3 of the league).",
      "" },
};

/* ------------------------------------------------------------------ */
/* records file: key=value lines                                       */

void records_load(void) {
    memset(&REC, 0, sizeof REC);
    for (int i = 0; i < NUM_SCEN; i++) REC.best[i] = -1e9f;
    void *f = plat_fs_ready() ? plat_fopen(REC_FILE, 0) : NULL;
    if (!f) return;
    char buf[640];
    int n = plat_fread(f, buf, sizeof buf - 1);
    plat_fclose(f);
    if (n <= 0) return;
    buf[n] = 0;
    for (char *line = strtok(buf, "\n"); line; line = strtok(NULL, "\n")) {
        int k; float v; unsigned a, b;
        if (sscanf(line, "scenario%d=%u,%u,%f", &k, &a, &b, &v) == 4 && k >= 1 && k <= NUM_SCEN) {
            REC.stried[k - 1] = (uint16_t)a; REC.sdone[k - 1] = (uint16_t)b; REC.best[k - 1] = b ? v : -1e9f;
        } else if (sscanf(line, "challenges=%u,%u", &a, &b) == 2) { REC.cplayed = (uint16_t)a; REC.cwon = (uint16_t)b; }
    }
}

static void records_save(void) {
    if (!plat_fs_ready()) return;
    char buf[640]; int n = 0;
    n += snprintf(buf + n, sizeof buf - n, "# PicoMarket records: scenarioN=tried,won,best return %%\n");
    for (int i = 0; i < NUM_SCEN; i++)
        n += snprintf(buf + n, sizeof buf - n, "scenario%d=%u,%u,%.2f\n", i + 1, REC.stried[i], REC.sdone[i],
                      REC.sdone[i] ? REC.best[i] : 0.0f);
    n += snprintf(buf + n, sizeof buf - n, "challenges=%u,%u\n", REC.cplayed, REC.cwon);
    void *f = plat_fopen(REC_FILE, 1);
    if (!f) return;
    plat_fwrite(f, buf, n);
    plat_fclose(f);
}

/* ------------------------------------------------------------------ */
/* measuring                                                           */

static int mkt_etf(void) {
    for (int i = etf0(); i < G.nassets; i++) if (G.a[i].etf && G.a[i].etf_sec == 255) return i;
    return -1;
}

static float index_level(void) {
    int m = mkt_etf();
    return m >= 0 ? G.a[m].price : (float)index_value(0);
}

double scn_index_ret(void) {
    return G.scn.start_idx > 0 ? index_level() / G.scn.start_idx - 1 : 0;
}

int scn_rank(void) {
    double me = equity_of(0) / G.scn.start_eq - 1;
    int r = 1;
    for (int w = 1; w <= G.nbrokers; w++) {
        const Account *b = &G.acc[w];
        if (b->active && b->start > 0 && equity_of(w) / b->start - 1 > me) r++;
    }
    return r;
}

double scn_invested(void) {
    const Account *me = &G.acc[0];
    double v = 0, eq = equity_of(0);
    for (int i = 0; i < G.nassets; i++) {
        const Asset *a = &G.a[i];
        if (!me->pos[i] || a->stable || (a->bond && a->sector == SEC_B_BILL)) continue;
        v += fabs(me->pos[i]) * a->price;
    }
    v += opt_value();
    for (int i = 0; i < NUM_DRV; i++) if (G.d[i].qty) v += drv_notional(i, fabs(G.d[i].qty), drv_price(i));
    return eq > 0 ? v / eq : 0;
}

void scn_short(double pnl) {
    if (G.scn.kind && G.scn.state == SS_RUNNING) G.scn.short_pnl += pnl;
}

const char *scn_forbids(int what) {
    if (!G.scn.kind || G.scn.state != SS_RUNNING || !(G.scn.restr & what)) return NULL;
    switch (what) {
        case R_SHORT:  return "This challenge forbids short selling";
        case R_CRYPTO: return "This challenge forbids buying crypto";
        case R_OPTS:   return "This challenge forbids options";
        default:       return "This challenge forbids futures & currencies";
    }
}

/* ------------------------------------------------------------------ */
/* text                                                                */

void scn_title(char *b, int len) {
    if (G.scn.kind == SK_SCENARIO) snprintf(b, len, "Scenario: %s", SCEN_NAME[G.scn.id % NUM_SCEN]);
    else if (G.scn.kind == SK_CHALLENGE) snprintf(b, len, "Challenge %06lu", (unsigned long)G.scn.code);
    else snprintf(b, len, "Free play");
}

void scn_goal_text(char *b, int len) {
    const Scn *s = &G.scn;
    char m[24];
    switch (s->goal) {
        case GL_REACH: fmt_money(m, s->start_eq * s->target); snprintf(b, len, "Reach %s net worth", m); break;
        case GL_END:   fmt_money(m, s->start_eq * s->target); snprintf(b, len, "Finish with at least %s", m); break;
        case GL_INDEX:
            if (s->target > 0) snprintf(b, len, "Beat the index fund by %.0f points", s->target * 100);
            else snprintf(b, len, "Finish ahead of the index fund");
            break;
        case GL_SHORT: fmt_money(m, s->start_eq * s->target); snprintf(b, len, "Make %s on short sales", m); break;
        case GL_RANK:  snprintf(b, len, "Finish in the top %d of the league", (int)s->target); break;
        default:       snprintf(b, len, "Win %.0f%% of 10+ round trips", s->target * 100); break;
    }
}

void scn_restr_text(char *b, int len) {
    const Scn *s = &G.scn;
    int n = 0; b[0] = 0;
    if (s->floor > 0) { char m[24]; fmt_money(m, s->start_eq * s->floor); n += snprintf(b + n, len - n, "Never below %s. ", m); }
    if (s->restr & R_INVEST) n += snprintf(b + n, len - n, "Keep 75%% invested (T-bills don't count). ");
    if ((s->restr & (R_CRYPTO | R_OPTS | R_FUT)) == (R_CRYPTO | R_OPTS | R_FUT)) n += snprintf(b + n, len - n, "Stocks, funds and bonds only. ");
    else {
        if (s->restr & R_SHORT)  n += snprintf(b + n, len - n, "No shorting. ");
        if (s->restr & R_CRYPTO) n += snprintf(b + n, len - n, "No crypto. ");
        if (s->restr & R_OPTS)   n += snprintf(b + n, len - n, "No options. ");
        if (s->restr & R_FUT)    n += snprintf(b + n, len - n, "No futures. ");
    }
    if (n && b[n - 1] == ' ') b[n - 1] = 0;
}

int scn_progress(char *b, int len) {
    const Scn *s = &G.scn;
    double eq = equity_of(0), ret = eq / s->start_eq - 1;
    char m[24];
    switch (s->goal) {
        case GL_REACH: case GL_END:
            fmt_money(m, eq);
            snprintf(b, len, "Net worth %s (%.0f%% of the goal)", m, 100 * eq / (s->start_eq * s->target));
            return eq >= s->start_eq * s->target ? 1 : -1;
        case GL_INDEX: {
            double ix = scn_index_ret();
            snprintf(b, len, "You %+.1f%%, index %+.1f%%", ret * 100, ix * 100);
            return ret - ix >= s->target ? 1 : -1;
        }
        case GL_SHORT:
            fmt_money(m, s->short_pnl);
            snprintf(b, len, "Profit on shorts so far: %s", m);
            return s->short_pnl >= s->start_eq * s->target ? 1 : -1;
        case GL_RANK: {
            int r = scn_rank();
            snprintf(b, len, "You are #%d of %d (%+.1f%%)", r, G.nbrokers + 1, ret * 100);
            return r <= (int)s->target ? 1 : -1;
        }
        default: {
            uint32_t n = G.rv_n;
            snprintf(b, len, "%lu round trips, %.0f%% won", (unsigned long)n, n ? 100.0 * G.rv_wins / n : 0.0);
            return n >= 10 && G.rv_wins >= s->target * n ? 1 : -1;
        }
    }
}

/* ------------------------------------------------------------------ */
/* starting                                                            */

static void begin(int kind, int id, int goal, float target, int days) {
    Scn *s = &G.scn;
    memset(s, 0, sizeof *s);
    s->kind = (uint8_t)kind; s->id = (uint8_t)id; s->goal = (uint8_t)goal;
    s->target = target; s->days = (int16_t)days;
    s->start_day = (int16_t)G.day;
    s->start_eq = s->min_eq = equity_of(0);
    s->start_idx = index_level();
}

static NewGameOpts opts(uint32_t seed, double cash, int ns, int nc, int nb) {
    NewGameOpts o;
    o.seed = seed; o.cash = cash; o.nstocks = ns; o.ncoins = nc; o.nbrokers = nb;
    return o;
}

/* fundamentals or rates changed: the price drifts toward the new fair value */
static void refair(Asset *a) { recompute_fair(a); }

void scn_start(int id) {
    static const uint32_t SEED[NUM_SCEN] = { 1979, 2018, 2008, 1000, 4848 };
    NewGameOpts o;
    switch (id) {
        case 1:  o = opts(SEED[id], 100000, 24, 16, 16); break;
        case 3:  o = opts(SEED[id], 1000, 40, 12, 16); break;
        case 4:  o = opts(SEED[id], 100000, 40, 12, 24); break;
        default: o = opts(SEED[id], 100000, 40, 8, 16); break;
    }
    world_new(&o);
    Macro *m = &G.m;
    switch (id) {
        case 0:   /* rate shock: hot inflation, inverted curve, a bank behind the curve */
            m->phase = PH_PEAK; m->phase_left = 70 + rnd_int(30);
            m->infl = 0.065f; m->gdp = 0.018f; m->rate = 0.045f;
            m->y2 = 0.058f; m->y10 = 0.047f; m->hy = 0.045f; m->inverted = 1;
            m->sentiment = 0.0f;
            for (int i = 0; i < G.nstocks; i++) refair(&G.a[i]);
            add_news(255, -1, "Inflation hits %.1f%%: the central bank signals big hikes", m->infl * 100);
            add_news(255, -1, "Yield curve inverted: 10Y %.2f%% below 2Y %.2f%%", m->y10 * 100, m->y2 * 100);
            begin(SK_SCENARIO, id, GL_INDEX, 0, DAYS_PER_YEAR);
            G.scn.restr = R_INVEST;             /* hiding in cash would be too easy */
            break;
        case 1: { /* crypto winter: a frothy top, and you're already in */
            m->c_bull = 1; m->c_sent = 0.8f; m->c_left = 12 + rnd_int(10);
            Account *me = &G.acc[0];
            int nc = 0;
            for (int i = G.nstocks; i < G.nstocks + n_coins(); i++) {
                Asset *a = &G.a[i];
                if (a->stable) continue;
                a->hype = 0.7f; a->hype_up = 0; a->hype_left = (int16_t)(5 + rnd_int(15));
                nc++;
            }
            double each = nc ? me->cash * 0.9 / nc : 0;
            for (int i = G.nstocks; i < G.nstocks + n_coins() && nc; i++) {
                Asset *a = &G.a[i];
                if (a->stable) continue;
                double q = lot_round(a, (float)(each / a->price));
                me->pos[i] = q; me->avg[i] = a->price;
                a->retail_pos -= q;                     /* the coins come from the crowd */
                me->cash -= q * a->price;
            }
            me->eq_prev = equity_of(0);
            add_news(255, 1, "Crypto: every coin is up; taxi drivers give tips");
            begin(SK_SCENARIO, id, GL_END, 0.70f, DAYS_PER_YEAR);
            break;
        }
        case 2: { /* bankrupt-or-bust: debt everywhere, the cycle turning */
            m->phase = PH_PEAK; m->phase_left = 25 + rnd_int(15);
            m->hy = 0.055f; m->sentiment = 0.3f;
            int n = 0;
            for (int i = 0; i < G.nstocks && n < 8; i += 5) {
                Asset *a = &G.a[i];
                a->debt = a->revenue * 1.6f;
                a->margin = a->base_margin = -0.02f;
                refair(a);
                a->drift_gap = 0.25f;                   /* still priced for good times */
                n++;
            }
            add_news(255, 0, "Analysts: corporate debt at record highs");
            begin(SK_SCENARIO, id, GL_SHORT, 0.10f, DAYS_PER_YEAR);
            break;
        }
        case 3:
            begin(SK_SCENARIO, id, GL_REACH, 100.0f, 2 * DAYS_PER_YEAR);
            break;
        default:
            begin(SK_SCENARIO, id, GL_RANK, 3, DAYS_PER_YEAR);
            break;
    }
    REC.stried[id]++;
    records_save();
}

uint32_t scn_random_code(void) {
    return 100000 + hash32(plat_ms() * 2654435761u ^ 0x5CE7) % 900000;
}

void scn_challenge(uint32_t code) {
    uint32_t h = hash32(code ^ 0xC4A11E6Eu);
#define PICK(n) (int)((h = hash32(h)) % (n))
    NewGameOpts o = opts(hash32(h) % 1000000, 100000, 40, 12, 16);
    world_new(&o);
    static const int DAYS[] = { 63, 126, 252 };
    int days = DAYS[PICK(3)];
    float yrs = days / (float)DAYS_PER_YEAR;
    int goal, restr = 0;
    float target, floor_ = 0;
    for (;;) {
        goal = PICK(NUM_GL);
        if (goal == GL_SHORT && !CFG.f_short) continue;
        break;
    }
    static const float PACE[] = { 0.15f, 0.30f, 0.50f };
    float pace = PACE[PICK(3)];
    switch (goal) {
        case GL_REACH:   target = 1 + pace * yrs * 2; break;
        case GL_END:     target = 1 + pace * yrs; floor_ = PICK(2) ? 0.9f : 0; break;
        case GL_INDEX:   target = pace * 0.4f * yrs; break;
        case GL_SHORT:   target = 0.05f + pace * 0.3f * yrs; break;
        case GL_RANK:    target = (float)(1 + PICK(5)); break;
        default:         target = 0.5f + PICK(3) * 0.1f; break;
    }
    if (goal != GL_END && PICK(3) == 0) floor_ = 0.8f;
    switch (PICK(8)) {
        case 0: if (goal != GL_SHORT) restr = R_SHORT; break;
        case 1: restr = R_CRYPTO; break;
        case 2: restr = R_OPTS; break;
        case 3: restr = R_FUT; break;
        case 4: restr = R_CRYPTO | R_OPTS | R_FUT; break;
        default: break;
    }
#undef PICK
    begin(SK_CHALLENGE, 0, goal, target, days);
    G.scn.code = code;
    G.scn.floor = floor_;
    G.scn.restr = (uint8_t)restr;
    REC.cplayed++;
    records_save();
}

/* ------------------------------------------------------------------ */
/* after each close                                                    */

static void decide(int won, int why) {
    Scn *s = &G.scn;
    s->why = (uint8_t)why;
    s->state = (uint8_t)(won ? SS_WON : SS_LOST);
    s->final = equity_of(0) / s->start_eq - 1;
    s->ranked = G.cheated == 0;
    char t[40]; scn_title(t, sizeof t);
    snprintf(EV.msg, sizeof EV.msg, "%s %s", t, won ? "won!" : "lost");
    EV.flags |= EV_PAUSE;
    add_news(255, won ? 1 : -1, "%s: %s (%+.1f%%)", t, won ? "goal reached" : "goal missed", s->final * 100);
    if (!s->ranked) return;
    if (s->kind == SK_SCENARIO) {
        if (won) {
            if (!REC.sdone[s->id] || s->final * 100 > REC.best[s->id]) REC.best[s->id] = (float)(s->final * 100);
            REC.sdone[s->id]++;
        }
    } else if (won) REC.cwon++;
    records_save();
}

void scn_day(void) {
    Scn *s = &G.scn;
    if (!s->kind || s->state != SS_RUNNING || s->start_eq <= 0) return;
    double eq = equity_of(0);
    if (eq < s->min_eq) s->min_eq = eq;
    if (s->floor > 0 && eq < s->start_eq * s->floor) { decide(0, WHY_FLOOR); return; }
    if ((s->restr & R_INVEST) && G.day - s->start_day > 5) {
        double inv = scn_invested();
        if (inv < 0.75) {
            if (s->warned) { decide(0, WHY_INVEST); return; }
            s->warned = 1;
            snprintf(EV.msg, sizeof EV.msg, "Only %.0f%% invested: get to 75%% by the next close", inv * 100);
            EV.flags |= EV_PAUSE;
        } else s->warned = 0;
    }
    char b[64];
    int ok = scn_progress(b, sizeof b) > 0;
    if (ok && (s->goal == GL_REACH || s->goal == GL_SHORT)) { decide(1, WHY_GOAL); return; }   /* reached early */
    if (G.day - s->start_day >= s->days) decide(ok, ok ? WHY_GOAL : WHY_TIME);
}
