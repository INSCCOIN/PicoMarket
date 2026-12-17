/* Simulation clock: hourly price formation, news, earnings, macro cycle. */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "game.h"
#include "settings.h"

#define MKT_VOL   0.16f
#define CRYPTO_VOL 0.60f
#define TICKS_PER_YEAR ((float)(DAYS_PER_YEAR * HOURS_PER_DAY))

static int opt_held(int ai) {
    for (int k = 0; k < MAX_OPTS; k++) if (G.opt[k].active && G.opt[k].asset == ai) return 1;
    return 0;
}

void add_news(int asset, int tone, const char *fmt, ...) {
    News *n = &G.news[G.news_head];
    memset(n, 0, sizeof *n);
    n->day = G.day; n->hour = G.hour; n->asset = asset; n->tone = tone;
    va_list ap; va_start(ap, fmt);
    vsnprintf(n->text, sizeof n->text, fmt, ap);
    va_end(ap);
    G.news_head = (G.news_head + 1) % MAX_NEWS;
    if (G.news_n < MAX_NEWS) G.news_n++;
    if (asset < G.nassets && (G.ppos[asset] != 0 || opt_held(asset))) game_sfx(SFX_NEWS);
}

static void move_yields(float d2, float d10, float dhy);
static void index_change(int ai, int join);

/* ---------- index funds ---------- */
/* in the index: listed for a week, and not in a debt crisis */
int in_index(const Asset *s) {
    return is_stock(s) && !s->delisted && !s->distress && !(s->listed_day >= 0 && G.day - s->listed_day < 5);
}
int etf_holds(const Asset *e, const Asset *s) {
    return e->etf && in_index(s) && (e->etf_sec == 255 || e->etf_sec == s->sector);
}

/* what a parallel rise in yields does to an asset's value */
float rate_shock(int ai, float dy) {
    Asset *a = &G.a[ai];
    if (a->bond) return expf(-bond_duration(a) * dy) - 1;
    if (a->etf) {
        double cap = 0, chg = 0;
        for (int i = 0; i < G.nstocks; i++) if (etf_holds(a, &G.a[i])) {
            double w = (double)G.a[i].price * G.a[i].shares;
            cap += w; chg += w * rate_shock(i, dy);
        }
        return cap > 0 ? (float)(chg / cap) : 0;
    }
    if (!is_stock(a) || a->delisted) return 0;
    float old = a->fair, y = G.m.y10;
    G.m.y10 += dy; recompute_fair(a);
    float r = a->fair / old - 1;
    G.m.y10 = y; a->fair = old;
    return r;
}

/* after a big day, say what drove it */
static void market_wrap(int hp) {
    int pp = (hp - 1 + HIST) % HIST;
    if (!(G.idx_hist[pp] > 0) || !G.nstocks) return;
    float r = G.idx_hist[hp] / G.idx_hist[pp] - 1;
    if (fabsf(r) < 0.015f) return;
    float sr[NUM_STOCK_SECTORS] = { 0 }; int sn[NUM_STOCK_SECTORS] = { 0 };
    for (int i = 0; i < G.nstocks; i++) {
        const Asset *a = &G.a[i];
        if (a->delisted || !(a->prev_close > 0)) continue;
        sr[a->sector] += a->price / a->prev_close - 1; sn[a->sector]++;
    }
    int best = -1, worst = -1;
    for (int s = 0; s < NUM_STOCK_SECTORS; s++) if (sn[s]) {
        sr[s] /= sn[s];
        if (best < 0 || sr[s] > sr[best]) best = s;
        if (worst < 0 || sr[s] < sr[worst]) worst = s;
    }
    if (best < 0) return;
    float dy = (G.y10_hist[hp] - G.y10_hist[pp]) / 100.0f;
    const char *why = r < 0 && dy > 0.05f ? "as yields jumped" : r > 0 && dy < -0.05f ? "as yields fell"
                    : r < 0 && G.m.sentiment < -0.2f ? "on recession fears" : r > 0 && G.m.sentiment > 0.2f ? "on growth hopes"
                    : r < 0 ? "on heavy selling" : "on broad buying";
    add_news(NO_ASSET, r > 0 ? 1 : -1, "Stocks %+.1f%% %s; %s %+.1f%%, 10Y %+.2f",
             r * 100, why, sector_name(r > 0 ? best : worst), (r > 0 ? sr[best] : sr[worst]) * 100, dy);
}

/* each ETF's value moves with the market value of what it holds since the last valuation */
void etf_update(void) {
    if (!G.netfs) return;
    static double now[MAX_ETFS], ref[MAX_ETFS];
    for (int k = 0; k < G.netfs; k++) now[k] = ref[k] = 0;
    for (int i = 0; i < G.nstocks; i++) {
        Asset *s = &G.a[i];
        if (!in_index(s) || !(s->etf_ref > 0)) { s->etf_ref = s->price; continue; }
        double c = (double)s->price * s->shares, r = (double)s->etf_ref * s->shares;
        now[0] += c; ref[0] += r;
        for (int k = 1; k < G.netfs; k++) if (G.a[etf0() + k].etf_sec == s->sector) { now[k] += c; ref[k] += r; }
        s->etf_ref = s->price;
    }
    for (int k = 0; k < G.netfs; k++) {
        Asset *e = &G.a[etf0() + k];
        if (ref[k] > 0) e->fair *= (float)(now[k] / ref[k]);
        if (!(e->fair > 0.01f)) e->fair = 0.01f;
        e->mid = e->fair; e->price = tick_round(e, e->mid);
        if (e->price > e->hi) e->hi = e->price;
        if (e->price < e->lo) e->lo = e->price;
    }
}

/* a stock paid a dividend: the funds holding it collect their share for the monthly payout */
static void etf_collect(int ai, float per_share) {
    const Asset *s = &G.a[ai];
    for (int k = 0; k < G.netfs; k++) {
        Asset *e = &G.a[etf0() + k];
        if (!etf_holds(e, s)) continue;
        double cap = 0;
        for (int i = 0; i < G.nstocks; i++) if (etf_holds(e, &G.a[i])) cap += (double)G.a[i].price * G.a[i].shares;
        if (cap > 0) e->div_amt += (float)(e->fair * per_share * s->shares / cap);
    }
}

/* ---------- bonds ---------- */
static const float BOND_DUR[MAX_BONDS] = { 1.9f, 8.0f, 4.0f, 0.25f, 17.0f, 7.0f, 6.0f };
float bond_duration(const Asset *a) {
    int k = a->sector - SEC_B_GOV2;
    return BOND_DUR[k >= 0 && k < MAX_BONDS ? k : 0];
}
/* inflation the market expects over ten years: today's, pulled toward the 2% target */
static float infl_expect(void) { return 0.5f * G.m.infl + 0.5f * 0.02f; }
float bond_yield(const Asset *a) {
    switch (a->sector) {
        case SEC_B_GOV2:  return G.m.y2;
        case SEC_B_GOV10: return G.m.y10;
        case SEC_B_BILL:  return G.m.rate > 0.0015f ? G.m.rate - 0.001f : 0.0005f;
        case SEC_B_GOV30: return G.m.y10 + 0.35f * (G.m.y10 - G.m.y2) + 0.002f;   /* term premium */
        case SEC_B_INFL:  return (G.m.y10 - infl_expect()) + G.m.infl;            /* real yield plus inflation */
        case SEC_B_MUNI:  return 0.75f * G.m.y10 + 0.05f * G.m.hy;                 /* tax-free, so it yields less */
        default:          return 0.5f * (G.m.y2 + G.m.y10) + G.m.hy;
    }
}

void recompute_fair(Asset *a) {
    if (is_fund(a)) return;                    /* fund values are tracked in price_step / etf_update */
    if (a->stable) { a->fair = 1.0f; return; }
    if (a->crypto) {
        float f = a->adoption / a->supply * (1.0f + 0.6f * G.m.c_sent) * expf(0.6f * a->hype);
        a->fair = f > 1e-7f ? f : 1e-7f;
        return;
    }
    /* enterprise value from operating profit, minus debt, with a sales floor */
    /* long rates discount the future: growth companies feel them most; credit stress hurts too */
    float rate_k = 50.0f + 600.0f * (a->growth > 0 ? a->growth : 0);
    float mult = 12.0f + a->growth * 50.0f - (G.m.y10 - 0.04f) * rate_k - (G.m.hy - 0.04f) * 20.0f + G.m.sentiment * 2.0f;
    mult = clampf(mult, 4.0f, 45.0f);
    float ebit = a->revenue * a->margin;
    float ev = ebit > 0 ? ebit * mult : a->revenue * 0.3f;
    float eqv = ev - a->debt * 0.8f * (1 + (G.m.hy > 0.04f ? (G.m.hy - 0.04f) * 5 : 0));
    float floor_v = a->revenue * 0.25f;
    float f = (eqv > floor_v ? eqv : floor_v) / a->shares;
    a->fair = f > 0.05f ? f : 0.05f;
}

double index_value(int crypto) {
    double v = 0;
    for (int i = 0; i < G.nassets; i++) {
        const Asset *a = &G.a[i];
        if (a->crypto != crypto || a->stable || a->delisted || is_fund(a)) continue;
        v += (double)a->price * (crypto ? a->supply : a->shares);
    }
    return v;
}

/* PX and the crypto index are price-return indexes: each step they move by
 * how their members' prices moved, weighted by market value. New listings,
 * share issues, buybacks and coin supply changes don't move them; the base
 * (the divisor) is set so that 1000 * index_value / base gives the level. */
static double G_idx_level[2];   /* the last level, so composition changes leave it */
/* a new or loaded world: start the chain from where the base puts it */
void index_reset(void) {
    G_idx_level[0] = G_idx_level[1] = 0;
    for (int i = 0; i < G.nassets; i++) G.a[i].idx_ref = 0;
    index_chain();
}
void index_chain(void) {
    for (int cr = 0; cr < 2; cr++) {
        float *base = cr ? &G.cidx_base : &G.idx_base;
        double now = 0, ref = 0, all = 0;
        for (int i = 0; i < G.nassets; i++) {
            Asset *a = &G.a[i];
            if (a->crypto != cr || a->stable || a->delisted || is_fund(a)) { a->idx_ref = 0; continue; }
            double q = cr ? a->supply : a->shares, v = (double)a->price * q;
            all += v;
            if (a->idx_ref > 0) { now += v; ref += (double)a->idx_ref * q; }
            a->idx_ref = a->price;
        }
        if (!(*base > 0) || !(all > 0)) continue;
        if (ref > 0 && now > 0) {
            double prev = G_idx_level[cr] > 0 ? G_idx_level[cr] : 1000.0 * all / *base;
            double lv = prev * now / ref;
            G_idx_level[cr] = lv;
            *base = (float)(1000.0 * all / lv);
        } else G_idx_level[cr] = 1000.0 * all / *base;
    }
}

/* move an asset's price by a news gap; halt on big moves */
static void gap(Asset *a, float lg) {
    if (a->stable || a->delisted) return;
    a->mid *= expf(lg);
    a->price = tick_round(a, a->mid);
    if (a->price > a->hi) a->hi = a->price;
    if (a->price < a->lo) a->lo = a->price;
    if (fabsf(lg) > 0.15f && !a->halted) {
        a->halted = 1 + (fabsf(lg) > 0.3f);
        add_news((int)(a - G.a), 0, "%s halted pending news (%+.0f%%)", a->tk, (expf(lg) - 1) * 100);
    }
}

/* change fundamentals and price in ~50% of the fair value change at once */
static void apply_fund_news(Asset *a, float frac_rev, float d_growth, float d_margin, float frac_shares, float frac_adopt, float extra_gap) {
    float old = a->fair;
    /* quiet companies get quieter news */
    float k = a->crypto ? 1.0f : clampf(a->vol / 0.32f, 0.4f, 1.4f);
    frac_rev *= k; d_growth *= k; d_margin *= k; extra_gap *= k;
    a->revenue *= 1 + frac_rev;
    a->growth += d_growth;
    a->margin = clampf(a->margin + d_margin, -0.3f, 0.6f);
    a->shares *= 1 + frac_shares;
    a->adoption *= 1 + frac_adopt;
    recompute_fair(a);
    float lg = 0.5f * logf(a->fair / old) + extra_gap;
    gap(a, lg);
    a->last_news = G.day;
    a->news_sig = lg;
}

/* news from outside this file: real news changes the company, the rest is just mood */
void news_gap(int ai, float lg, int real) {
    Asset *a = &G.a[ai];
    if (a->delisted || a->stable) return;
    if (real && !a->crypto) {
        float old = a->fair;
        a->revenue *= expf(lg);
        recompute_fair(a);
        (void)old;
        gap(a, lg);
    } else gap(a, lg);
    a->last_news = (int16_t)G.day; a->news_sig = lg;
}

/* ---------- company & crypto news ---------- */
static void company_news(void) {
    int i = rnd_int(G.nstocks);
    Asset *a = &G.a[i];
    if (a->delisted) return;
    bool good = rnd_f() < 0.5f + 0.1f * G.m.sentiment;
    int k = rnd_int(7);
    if (good) {
        switch (k) {
            case 0: { float r = rnd_range(0.03f, 0.08f); apply_fund_news(a, r, 0, 0, 0, 0, 0);
                      add_news(i, 1, "%s wins a major multi-year contract", a->name); break; }
            case 1: { float g = rnd_range(0.02f, 0.06f); apply_fund_news(a, 0, g, 0, 0, 0, 0);
                      add_news(i, 1, "%s raises full-year guidance", a->name); break; }
            case 2: { float g = rnd_range(0.01f, 0.04f); apply_fund_news(a, 0.01f, g, 0, 0, 0, 0);
                      add_news(i, 1, "%s unveils a well-reviewed new product", a->name); break; }
            case 3: { float s = rnd_range(0.02f, 0.05f); apply_fund_news(a, 0, 0, 0, -s, 0, 0.01f);
                      add_news(i, 1, "%s announces a %.0f%% share buyback", a->name, s * 100); break; }
            case 4: if (a->sector == SEC_HEALTH) { apply_fund_news(a, rnd_range(0.05f, 0.15f), 0.02f, 0, 0, 0, 0);
                      add_news(i, 1, "Regulators approve %s's lead treatment", a->name); break; }
                    /* fallthrough */
            case 5: apply_fund_news(a, 0, 0, 0, 0, 0, rnd_range(0.02f, 0.04f));
                    add_news(i, 1, "Analysts upgrade %s to Buy", a->tk); break;
            default: apply_fund_news(a, 0, 0, 0, 0, 0, rnd_range(0.08f, 0.2f));
                    add_news(i, 1, "Takeover rumours swirl around %s", a->name); break;
        }
    } else {
        switch (k) {
            case 0: apply_fund_news(a, -rnd_range(0.03f, 0.08f), 0, 0, 0, 0, 0);
                    add_news(i, -1, "%s loses a key customer", a->name); break;
            case 1: apply_fund_news(a, 0, -rnd_range(0.02f, 0.06f), 0, 0, 0, 0);
                    add_news(i, -1, "%s cuts its outlook", a->name); break;
            case 2: apply_fund_news(a, 0, -0.01f, -rnd_range(0.01f, 0.03f), 0, 0, -0.02f);
                    add_news(i, -1, "%s CEO resigns unexpectedly", a->name); break;
            case 3: apply_fund_news(a, -rnd_range(0.02f, 0.06f), 0, -0.01f, 0, 0, 0);
                    add_news(i, -1, "%s issues a product recall", a->name); break;
            case 4: apply_fund_news(a, 0, 0, -rnd_range(0.005f, 0.02f), 0, 0, 0);
                    add_news(i, -1, "%s faces a class-action lawsuit", a->name); break;
            case 5: apply_fund_news(a, 0, 0, 0, 0, 0, -rnd_range(0.02f, 0.04f));
                    add_news(i, -1, "Analysts downgrade %s to Sell", a->tk); break;
            default: apply_fund_news(a, 0, -0.02f, -0.02f, 0, 0, -rnd_range(0.08f, 0.2f));
                    add_news(i, -1, "Accounting probe opened into %s", a->name); break;
        }
    }
}

static void sector_news(void) {
    int s = rnd_int(NUM_STOCK_SECTORS);
    bool good = rnd_f() < 0.5f;
    float g = good ? rnd_range(0.01f, 0.03f) : -rnd_range(0.01f, 0.03f);
    for (int i = 0; i < G.nstocks; i++)
        if (G.a[i].sector == s) apply_fund_news(&G.a[i], g * 0.5f, g, 0, 0, 0, 0);
    static const char *gw[] = { "demand surges for %s firms", "%s stocks rally on policy support", "input costs ease for %s sector" };
    static const char *bw[] = { "new regulation weighs on %s", "%s sector hit by supply shortages", "%s demand slows sharply" };
    char buf[48]; snprintf(buf, sizeof buf, good ? gw[rnd_int(3)] : bw[rnd_int(3)], sector_name(s));
    buf[0] = (char)(buf[0] >= 'a' && buf[0] <= 'z' ? buf[0] - 32 : buf[0]);
    add_news(NO_ASSET, good ? 1 : -1, "%s", buf);
}

static void crypto_news(void) {
    int nc = n_coins();
    if (nc <= 1) return;
    if (rnd_f() < 0.2f) {
        bool good = rnd_f() < 0.5f + 0.2f * G.m.c_sent;
        float d = good ? rnd_range(0.15f, 0.3f) : -rnd_range(0.15f, 0.3f);
        G.m.c_sent = clampf(G.m.c_sent + d, -1, 1);
        for (int i = G.nstocks; i < G.nassets; i++) if (G.a[i].crypto && !G.a[i].stable) {
            Asset *a = &G.a[i]; float old = a->fair; recompute_fair(a);
            gap(a, 0.5f * logf(a->fair / old) * a->beta);
        }
        add_news(NO_ASSET, good ? 1 : -1, good ? "Crypto: regulators approve spot crypto funds" : "Crypto: major regulator announces crackdown");
        return;
    }
    int i = G.nstocks + 1 + rnd_int(nc - 1);
    Asset *a = &G.a[i];
    int k = rnd_int(6);
    switch (k) {
        case 0: apply_fund_news(a, 0, 0, 0, 0, rnd_range(0.1f, 0.3f), 0);
                add_news(i, 1, "%s listed on a major exchange", a->tk); break;
        case 1: apply_fund_news(a, 0, 0, 0, 0, -rnd_range(0.15f, 0.4f), -0.05f);
                add_news(i, -1, "%s protocol exploit drains funds", a->name); break;
        case 2: a->growth += 0.05f; apply_fund_news(a, 0, 0, 0, 0, 0.05f, 0);
                add_news(i, 1, "%s network upgrade goes live", a->name); break;
        case 3: apply_fund_news(a, 0, 0, 0, 0, 0, -rnd_range(0.08f, 0.15f));
                add_news(i, -1, "Whale wallet dumps %s on exchanges", a->tk); break;
        case 4: if (a->sector == SEC_C_MEME) {
                    apply_fund_news(a, 0, 0, 0, 0, 0.05f, rnd_range(0.2f, 0.6f));
                    add_news(i, 1, "Celebrity post sends %s to the moon", a->tk); break; }
                /* fallthrough */
        default: apply_fund_news(a, 0, 0, 0, 0, rnd_range(0.03f, 0.08f), 0.02f);
                add_news(i, 1, "Developers flock to %s", a->name); break;
    }
}

/* ---------- earnings & dividends ---------- */
static float quarter_eps(const Asset *a) {
    return (a->revenue * a->margin - a->debt * G.m.rate * 0.7f) / 4.0f / a->shares;
}

void force_earnings(int ai) {
    Asset *a = &G.a[ai];
    if (!is_stock(a) || a->delisted || (a->listed_day >= 0 && G.day - a->listed_day < 20)) return;
    float actual = quarter_eps(a) * (1 + rnd_gauss() * 0.06f);
    float est = a->est_eps;
    float scale = fabsf(est);
    float sales_ps = a->revenue / 4.0f / a->shares * 0.03f;   /* avoid blow-ups near zero EPS */
    if (scale < sales_ps) scale = sales_ps;
    float surprise = clampf((actual - est) / scale, -0.6f, 0.6f);
    /* results carry information: margins and guidance move with the surprise */
    a->margin = clampf(a->margin + surprise * 0.004f, -0.3f, 0.6f);
    a->growth += surprise * 0.01f + rnd_gauss() * 0.004f;
    float old = a->fair;
    recompute_fair(a);
    float lg = 0.5f * logf(a->fair / old) + clampf(surprise * 0.5f, -0.12f, 0.12f) * clampf(a->vol / 0.32f, 0.4f, 1.4f);
    gap(a, lg);
    a->last_news = G.day; a->news_sig = lg;
    /* the market under-reacts: about 40% more follows over the next weeks */
    a->pead = (int16_t)lrintf(clampf(0.4f * lg, -0.3f, 0.3f) * 10000);
    char as[16], es[16]; fmt_price(as, actual); fmt_price(es, est);
    add_news(ai, surprise >= 0 ? 1 : -1, "%s EPS %s vs %s est: %s %+.0f%%", a->tk, as, es,
             surprise >= 0.02f ? "beat" : surprise <= -0.02f ? "miss" : "inline", surprise * 100);
    a->last_eps = actual;
    a->est_eps = quarter_eps(a) * (1 + a->growth / 4) * (1 + rnd_gauss() * 0.03f);
    /* guidance: management's view of next quarter; it carries real information */
    float guide = clampf(rnd_gauss() * 0.03f + (a->growth - a->base_growth) * 0.5f, -0.12f, 0.12f);
    if (fabsf(guide) >= 0.04f) {
        a->growth += guide * 0.3f;
        a->est_eps *= 1 + guide;
        float glg = guide * 1.2f * clampf(a->vol / 0.32f, 0.5f, 1.4f);
        gap(a, glg);
        a->news_sig += glg;
        a->pead = (int16_t)clampf(a->pead + 0.4f * glg * 10000, -3000, 3000);
        add_news(ai, guide > 0 ? 1 : -1, "%s %s its outlook for next quarter", a->tk, guide > 0 ? "raises" : "cuts");
    }
    /* buybacks: cash-rich, profitable companies retire shares */
    if (actual > 0 && a->margin > 0.08f && a->debt < a->revenue * 0.5f && rnd_f() < 0.12f && !G.frozen) {
        float b = rnd_range(0.005f, 0.02f);
        double before = index_value(0);
        float old2 = a->fair;
        a->shares *= 1 - b;
        recompute_fair(a);
        gap(a, 0.5f * logf(a->fair / old2) + 0.005f);
        double after = index_value(0);
        if (before > 0 && after > 0) G.idx_base *= (float)(after / before);
        char cap[24]; fmt_money(cap, (double)b * a->shares * a->price * 1e6);
        add_news(ai, 1, "%s announces a %s buyback (%.1f%% of shares)", a->tk, cap, b * 100);
    }
    if (a->payout > 0 && actual > 0) {
        a->div_amt = actual * a->payout;
        a->div_day = G.day + 10;
        char ds[16]; fmt_price(ds, a->div_amt);
        add_news(ai, 0, "%s declares %s%s dividend, ex-date in 2 wks", a->tk, CUR, ds);
    }
}

static int drip_on(const Asset *a) {
    return CFG.drip == 3 || (CFG.drip == 1 && (is_stock(a) || a->etf)) || (CFG.drip == 2 && a->bond);
}

static void pay_dividend(int ai) {
    Asset *a = &G.a[ai];
    float d = a->div_amt;
    double reinvest = 0;
    for (int w = 0; w <= G.nbrokers; w++) {
        Account *c = &G.acc[w];
        double q = pos_of(w, ai);
        if (q == 0) continue;
        double amt = q * d;     /* shorts owe it */
        c->cash += amt;
        if (w != OWNER_PLAYER) continue;
        log_player(ai, q > 0 ? SIDE_BUY : SIDE_SHORT, 1, (float)q, d, 0);
        if (amt > 0 && CFG.f_tax && CFG.tax_income && a->sector != SEC_B_MUNI) { double tx = amt * CFG.tax_rate / 100.0; tax_income(ai, amt); amt -= tx; }
        char m[20]; fmt_money(m, amt);
        if (amt > 0 && drip_on(a)) reinvest = amt;
        else snprintf(EV.msg, sizeof EV.msg, "Dividend %s: %s %s", a->tk, amt >= 0 ? "received" : "owed", m);
    }
    if (is_stock(a) && d > 0) etf_collect(ai, d);
    a->mid -= d; if (a->mid < 0.01f) a->mid = 0.01f;
    a->price = tick_round(a, a->mid);
    a->div_day = -1;
    /* reinvest at the price after the payout, as a dividend plan does */
    if (reinvest > 0) {
        G.drip_acc[ai] += (float)reinvest;
        float q = drip_buy(ai, G.drip_acc[ai]);
        G.drip_acc[ai] -= q * a->price;
        if (G.drip_acc[ai] < 0) G.drip_acc[ai] = 0;
        char m[20], qs[16]; fmt_money(m, reinvest); fmt_qty(qs, a, q);
        if (q > 0) snprintf(EV.msg, sizeof EV.msg, "Dividend %s %s reinvested: +%s", a->tk, m, qs);
        else {
            char s2[20]; fmt_money(s2, G.drip_acc[ai]);
            snprintf(EV.msg, sizeof EV.msg, "%.5s %.12s set aside to reinvest (%.12s)", a->tk, m, s2);
        }
    }
}

/* ---------- macro ---------- */
static const float PH_GDP[NUM_PHASES]  = { 0.032f, 0.015f, -0.02f, -0.008f, 0.025f };
static const float PH_INF[NUM_PHASES]  = { 0.030f, 0.042f, 0.022f, 0.012f, 0.020f };
/* markets look ahead: gloom peaks mid-recession and lifts at the trough */
static const float PH_SENT[NUM_PHASES] = { 0.4f, 0.2f, -0.35f, 0.0f, 0.35f };

static void macro_daily(void) {
    Macro *m = &G.m;
    if (--m->phase_left <= 0) {
        m->phase = (m->phase + 1) % NUM_PHASES;
        static const int lo[] = { 250, 40, 100, 30, 120 }, hi[] = { 600, 90, 220, 70, 250 };
        m->phase_left = lo[m->phase] + rnd_int(hi[m->phase] - lo[m->phase]);
        add_news(NO_ASSET, m->phase == PH_EXPANSION || m->phase == PH_RECOVERY ? 1 : (m->phase == PH_PEAK ? 0 : -1),
                 "Economists: economy enters %s phase", phase_name(m->phase));
    }
    m->gdp += (PH_GDP[m->phase] - m->gdp) * 0.02f + rnd_gauss() * 0.0008f;
    m->infl += (PH_INF[m->phase] - m->infl) * 0.015f + rnd_gauss() * 0.0006f;
    m->unemp = clampf(m->unemp + (0.045f - m->unemp) * 0.01f - (m->gdp - 0.02f) * 0.01f + rnd_gauss() * 0.0004f, 0.025f, 0.12f);
    m->sentiment = clampf(m->sentiment + (PH_SENT[m->phase] - m->sentiment) * 0.03f + rnd_gauss() * 0.025f, -1, 1);

    /* scheduled releases */
    if (G.day % 21 == 7)
        add_news(NO_ASSET, m->gdp > 0.015f ? 1 : -1, "Jobs report: unemployment %.1f%%, GDP %+.1f%%", m->unemp * 100, m->gdp * 100);
    /* a week before each meeting, markets settle on what they expect */
    if (G.day % 42 == 15) {
        float taylor = 0.01f + m->infl + 0.5f * (m->infl - 0.02f) + 0.5f * (m->gdp - 0.02f);
        float e = clampf(roundf((taylor - m->rate) / 0.0025f) * 0.0025f, -0.005f, 0.005f);
        if (m->rate + e < 0.0025f) e = 0.0025f - m->rate;
        m->exp_d = e;
        if (fabsf(e) < 0.001f) add_news(NO_ASSET, 0, "Markets expect the central bank to hold rates next week");
        else add_news(NO_ASSET, e < 0 ? 1 : -1, "Markets expect a %.2f%% rate %s next week", fabsf(e) * 100, e > 0 ? "hike" : "cut");
    }
    if (G.day % 42 == 20) {
        float taylor = 0.01f + m->infl + 0.5f * (m->infl - 0.02f) + 0.5f * (m->gdp - 0.02f);
        float d = clampf(roundf((taylor - m->rate) / 0.0025f) * 0.0025f, -0.005f, 0.005f);
        if (rnd_f() < 0.25f) d += rnd_f() < 0.5f ? 0.0025f : -0.0025f;   /* sometimes the bank surprises */
        d = clampf(d, -0.0075f, 0.0075f);
        if (m->rate + d < 0.0025f) d = 0.0025f - m->rate;
        float surprise = d - m->exp_d;                            /* what was expected is already in prices */
        m->exp_d = 0;
        m->rate += d;
        move_yields(0.3f * d + 0.6f * surprise, 0.1f * d + 0.25f * surprise, 0);   /* the 2-year moves with the bank */
        if (fabsf(d) < 0.001f) add_news(NO_ASSET, 0, "Central bank holds rates at %.2f%%", m->rate * 100);
        else add_news(NO_ASSET, d < 0 ? 1 : -1, "Central bank %s rates %.2f%% to %.2f%%", d > 0 ? "hikes" : "cuts", fabsf(d) * 100, m->rate * 100);
        if (fabsf(surprise) >= 0.001f) {
            float e = d - surprise;
            char ex[24];
            if (fabsf(e) < 0.001f) snprintf(ex, sizeof ex, "no change");
            else snprintf(ex, sizeof ex, "a %.2f%% %s", fabsf(e) * 100, e > 0 ? "hike" : "cut");
            add_news(NO_ASSET, surprise < 0 ? 1 : -1, "A surprise: markets had expected %s", ex);
            for (int i = 0; i < G.nstocks; i++) {
                Asset *a = &G.a[i];
                if (!a->delisted) gap(a, -surprise * 5.0f * (1 + 3.0f * (a->growth > 0 ? a->growth : 0)));
            }
            G.m.hm = clampf(G.m.hm * 1.3f, 0.25f, 10.0f);
        }
        /* rates reprice every stock: growth companies most */
        float gsum = 0, ssum = 0; int gn = 0, sn = 0;
        for (int i = 0; i < G.nstocks; i++) {
            Asset *a = &G.a[i];
            if (a->delisted) continue;
            float old = a->fair; recompute_fair(a);
            float lg = 0.5f * logf(a->fair / old);
            gap(a, lg);
            if (a->growth > 0.12f) { gsum += lg; gn++; } else if (a->growth < 0.06f) { ssum += lg; sn++; }
        }
        if (CFG.explain && fabsf(d) >= 0.001f && (gn || sn)) {
            float b10 = -BOND_DUR[1] * 0.15f * d;
            add_news(NO_ASSET, 0, "Why: growth stocks %+.1f%%, steady %+.1f%%, 10Y bonds %+.1f%%",
                     gn ? (expf(gsum / gn) - 1) * 100 : 0, sn ? (expf(ssum / sn) - 1) * 100 : 0, b10 * 100);
        }
    }
    /* crypto cycle */
    if (--m->c_left <= 0) {
        m->c_bull = !m->c_bull;
        m->c_left = m->c_bull ? 120 + rnd_int(250) : 80 + rnd_int(200);
        add_news(NO_ASSET, m->c_bull ? 1 : -1, m->c_bull ? "Crypto: analysts call the start of a bull cycle" : "Crypto: winter is coming, say traders");
    }
    m->c_sent = clampf(m->c_sent + ((m->c_bull ? 0.55f : -0.45f) - m->c_sent) * 0.02f + rnd_gauss() * 0.04f, -1, 1);
}

/* ---------- yields, once a day ---------- */
/* what markets expect: the 2-year leads the policy rate, the 10-year sits near
 * long-run growth plus inflation; at the peak of a cycle markets expect cuts,
 * so the curve inverts (10-year below 2-year) before recessions. */
static const float PH_Y2[NUM_PHASES] = { 0.004f, -0.002f, -0.010f, -0.004f, 0.004f };
static const float PH_TP[NUM_PHASES] = { 0.011f, 0.000f, 0.014f, 0.016f, 0.012f };
static const float PH_HY[NUM_PHASES] = { 0.035f, 0.040f, 0.062f, 0.055f, 0.042f };   /* a typical recession, not a crisis */
static void rates_daily(void) {
    Macro *m = &G.m;
    float y2t = m->rate + PH_Y2[m->phase];
    float y10t = 0.4f * m->rate + 0.6f * (0.01f + 0.5f * m->infl + 0.0125f) + PH_TP[m->phase];
    float hyt = PH_HY[m->phase] - 0.01f * m->sentiment;
    move_yields((y2t - m->y2) * 0.03f, (y10t - m->y10) * 0.02f, (hyt - m->hy) * 0.03f);
    /* a little hysteresis so the news doesn't flicker */
    int inv = m->inverted ? m->y10 < m->y2 + 0.0005f : m->y10 < m->y2 - 0.0005f;
    if (inv != m->inverted)
        add_news(NO_ASSET, inv ? -1 : 1, inv ? "Yield curve inverts: 10Y %.2f%% below 2Y %.2f%%" : "Yield curve un-inverts: 10Y %.2f%% vs 2Y %.2f%%", m->y10 * 100, m->y2 * 100);
    m->inverted = (uint8_t)inv;
    if (m->hy > 0.07f && rnd_f() < 0.02f) add_news(NO_ASSET, -1, "Credit markets strained: junk spreads at %.1f%%", m->hy * 100);
    /* the anchor of each stock and coin wanders */
    /* sector rotation: cyclicals lead out of the trough, defensives hold up late in the cycle */
    static const float ROT[NUM_PHASES] = { 0.06f, -0.10f, -0.12f, 0.12f, 0.12f };
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->stable || is_fund(a)) continue;
        a->drift_gap += -0.015f * a->drift_gap + rnd_gauss() * (a->crypto ? 0.02f : 0.01f);
        if (!a->crypto) a->drift_gap += 2.0f * a->cyc * ROT[m->phase] / DAYS_PER_YEAR;
    }
}

/* ---------- each coin's own life ---------- */
static void crypto_daily(void) {
    for (int i = G.nstocks; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (!a->crypto || a->delisted) continue;
        if (a->stable) {
            /* the peg: usually solid; in crypto panics it can slip, and sometimes break */
            float haz = 0.0006f * (1 + (G.m.c_sent < -0.4f ? 4 : 0) + (G.m.hc > 2 ? 6 : 0));
            if (fabsf(a->peg) < 0.002f) {
                if (a->unlock_pct) { a->unlock_pct = 0; add_news(i, 1, "%s regains its $1 peg", a->tk); }
                a->peg = 0;
                if (rnd_f() < haz) {
                    int bad = rnd_f() < 0.15f;
                    a->peg = bad ? -rnd_range(0.15f, 0.4f) : -rnd_range(0.02f, 0.08f);
                    a->unlock_pct = 1;
                    G.m.c_sent = clampf(G.m.c_sent + a->peg, -1, 1);
                    if (bad) {                                  /* the whole crypto market shakes */
                        for (int k = G.nstocks; k < G.nstocks + n_coins(); k++) {
                            Asset *c = &G.a[k];
                            if (c->stable || c->delisted) continue;
                            gap(c, -rnd_range(0.04f, 0.10f));
                            c->drift_gap -= 0.05f;
                        }
                        G.m.hc = clampf(G.m.hc * 1.8f, 0.25f, 10.0f);
                        add_news(NO_ASSET, -1, "Crypto: panic spreads as the stablecoin wobbles");
                    }
                    add_news(i, -1, bad ? "%s BREAKS its peg: trades at %.2f" : "%s slips off its peg to %.3f", a->tk, 1 + a->peg);
                }
            } else a->peg *= a->peg < -0.12f ? 0.97f : 0.8f;
            continue;
        }
        /* this coin's own hype cycle, on top of the shared crypto mood */
        float target = a->hype_up ? 0.6f : -0.5f;
        a->hype = clampf(a->hype + (target - a->hype) * 0.04f + rnd_gauss() * 0.05f, -1, 1);
        if (--a->hype_left <= 0) {
            a->hype_up = !a->hype_up;
            a->hype_left = (int16_t)(40 + rnd_int(160));
            if (rnd_f() < 0.4f) add_news(i, a->hype_up ? 1 : -1, a->hype_up ? "Buzz builds around %s" : "Interest in %s fades", a->name);
        }
        /* token unlocks: announced two weeks ahead, then new supply hits */
        if (a->unlock_day >= 0) {
            if (a->unlock_day - G.day == 10)
                add_news(i, -1, "%s: %d%% of supply unlocks in 2 weeks", a->tk, a->unlock_pct);
            if (a->unlock_day <= G.day) {
                float f = a->unlock_pct / 100.0f;
                a->supply *= 1 + f;
                float old = a->fair; recompute_fair(a);
                gap(a, 0.5f * logf(a->fair / old) - f * 0.3f);
                a->last_news = (int16_t)G.day; a->news_sig = -f;
                add_news(i, -1, "%s token unlock: supply up %d%%", a->tk, a->unlock_pct);
                if (rnd_f() < 0.75f) { a->unlock_day = (int16_t)(G.day + 60 + rnd_int(150)); a->unlock_pct = (uint8_t)(2 + rnd_int(11)); }
                else a->unlock_day = -1;
            }
        }
        /* halvings (layer 1s) and buy-back burns (payments, DeFi) */
        if (a->supply_day >= 0 && a->supply_day <= G.day) {
            if (a->sector == SEC_C_L1) {
                a->inflation *= 0.5f;
                a->adoption *= 1.04f;
                add_news(i, 1, "%s halving: new supply cut in half", a->tk);
                a->supply_day = (int16_t)(G.day + 400 + rnd_int(300));
            } else {
                float b = rnd_range(0.005f, 0.02f);
                a->supply *= 1 - b;
                add_news(i, 1, "%s burns %.1f%% of its supply", a->tk, b * 100);
                a->supply_day = (int16_t)(G.day + 120 + rnd_int(80));
            }
            float old = a->fair; recompute_fair(a);
            gap(a, 0.4f * logf(a->fair / old));
            a->last_news = (int16_t)G.day; a->news_sig = 0.03f;
        }
    }
}

/* ---------- end of day ---------- */
static void end_of_day(void) {
    index_chain();
    /* bars & indices */
    int hp = G.hist_pos;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        bar_set(a, hp, a->open, a->hi, a->lo, a->price, a->vol_today);
    }
    G.idx_hist[hp] = G.idx_base > 0 ? (float)(1000.0 * index_value(0) / G.idx_base) : 0;
    G.cidx_hist[hp] = G.cidx_base > 0 ? (float)(1000.0 * index_value(1) / G.cidx_base) : 0;
    G.eq_hist[hp] = equity_of(0);
    G.y2_hist[hp] = (int16_t)lrintf(G.m.y2 * 10000); G.y10_hist[hp] = (int16_t)lrintf(G.m.y10 * 10000);
    if (CFG.explain && G.hist_n > 1) market_wrap(hp);
    G.hist_pos = (hp + 1) % HIST;
    if (G.hist_n < HIST) G.hist_n++;
    if (G.eq_hist[hp] > G.peak_eq) G.peak_eq = G.eq_hist[hp];

    Macro *m = &G.m;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->stable || is_fund(a)) continue;
        if (!a->crypto) {
            float macro = a->cyc * (m->gdp - 0.02f) * 3.0f;
            a->revenue *= expf((a->growth + macro) / DAYS_PER_YEAR + rnd_gauss() * 0.004f);
            float tm = a->base_margin * (1 + a->cyc * (m->gdp - 0.02f) * 4.0f);
            a->margin += (tm - a->margin) * 0.01f + rnd_gauss() * 0.0005f;
            a->growth += (a->base_growth - a->growth) * 0.006f + rnd_gauss() * 0.0007f;
        } else {
            a->adoption *= expf((a->growth + m->c_sent * 0.6f) / DAYS_PER_YEAR + rnd_gauss() * 0.01f);
            a->supply *= expf(a->inflation / DAYS_PER_YEAR);
            a->growth += (a->base_growth - a->growth) * 0.01f + rnd_gauss() * 0.003f;
        }
        recompute_fair(a);
        if (a->pead) { a->pead = (int16_t)(a->pead * 0.95f); if (abs(a->pead) < 5) a->pead = 0; }
    }
    G.cpi = price_level() * exp(m->infl / DAYS_PER_YEAR);     /* what cash buys shrinks with inflation */
    /* earnings and dividends */
    for (int i = 0; i < G.nstocks; i++) {
        Asset *a = &G.a[i];
        if ((G.day + a->earn_off) % EARN_PERIOD == 0 && CFG.f_earnings && !G.frozen) force_earnings(i);
        if (a->div_day >= 0 && a->div_day <= G.day && !G.frozen) pay_dividend(i);   /* waits out a freeze */
    }
    /* bond funds pay out their interest every month */
    for (int i = bond0(); i < etf0(); i++) {
        Asset *a = &G.a[i];
        if (!a->bond || G.frozen || (G.day + a->earn_off) % 21) continue;
        a->div_amt = a->price * bond_yield(a) * 21 / DAYS_PER_YEAR;
        pay_dividend(i);
        a->fair -= a->div_amt;
        a->mid = a->fair; a->price = tick_round(a, a->mid);
    }
    /* index funds revalue, then pass on the dividends they collected, monthly */
    etf_update();
    for (int i = etf0(); i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (!a->etf || G.frozen || (G.day + a->earn_off) % 21 || a->div_amt <= 0) continue;
        float d = a->div_amt;
        pay_dividend(i);
        a->fair -= d; a->div_amt = 0;
        a->mid = a->fair; a->price = tick_round(a, a->mid);
    }
    /* interest and borrow fees */
    for (int w = 0; w <= G.nbrokers; w++) {
        Account *c = &G.acc[w];
        if (!c->active) continue;
        double fc = free_cash(w);
        if (fc > 0) {
            double in = fc * (m->rate - 0.01f > 0 ? m->rate - 0.01f : 0) / DAYS_PER_YEAR;
            c->cash += in;
            if (w == OWNER_PLAYER) tax_income(NO_ASSET, in);
        }
        double fee = 0;
        for (int i = 0; i < G.nassets; i++) if (pos_of(w, i) < 0) {
            Asset *a = &G.a[i];
            float flt = (a->crypto ? a->supply : a->shares) * 1e6f;
            float rate = 0.01f + 0.25f * clampf(a->short_int / flt * 20.0f, 0, 4);
            fee += -pos_of(w, i) * a->price * rate / DAYS_PER_YEAR;
        }
        c->cash -= fee; c->fees += fee;
    }
    bank_daily();
    opt_expire();
    if (!G.frozen) { corp_daily(); split_check(); }

    /* day orders expire */
    int expired = 0;
    for (int i = 0; i < MAX_ORDERS; i++) {
        Order *o = &G.ord[i];
        if (o->active && !o->gtc) { o->active = 0; if (o->owner == OWNER_PLAYER) expired++; }
    }
    if (expired) snprintf(EV.msg, sizeof EV.msg, "%d day order%s expired at the close", expired, expired > 1 ? "s" : "");

    if (!G.frozen) { macro_daily(); rates_daily(); crypto_daily(); brokers_daily(); }
    drv_day();
    tips_day();
    journal_day();
    G.acc[0].eq_prev = equity_of(0);       /* "today" starts again for the player */

    if ((G.day + 1) % DAYS_PER_YEAR == 0) tax_year_end();
    G.day++;
    scn_day();
    if (G.day % DAYS_PER_YEAR == 0) game_sfx(SFX_YEAR);
    else if (G.day % 21 == 0) game_sfx(SFX_MONTH);
    else if (G.day % 5 == 0) game_sfx(SFX_WEEK);
    else game_sfx(SFX_BELL);
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        a->prev_close = a->price;
        a->open = a->hi = a->lo = a->price;
        a->vol_today = 0;
    }
}

/* ---------- hourly tick ---------- */
/* variance multiplier with streaks: shocks raise it for a while, falls more than rises */
static float garch(float h, float z, float a, float b, float g) {
    float z2 = z * z;
    h = (1 - a - b - g * 0.5f) + a * h * z2 + (z < 0 ? g * h * z2 : 0) + b * h;
    return clampf(h, 0.25f, 10.0f);
}

/* every change in yields reprices the bond funds: duration times the change */
void admin_yield(int which, float v) {
    Macro *m = &G.m;
    move_yields(which == 0 ? v - m->y2 : 0, which == 1 ? v - m->y10 : 0, which == 2 ? v - m->hy : 0);
    for (int i = 0; i < G.nstocks; i++) if (!G.a[i].delisted) recompute_fair(&G.a[i]);
}

int admin_depeg(float peg) {
    for (int i = G.nstocks; i < G.nstocks + n_coins(); i++) {
        Asset *a = &G.a[i];
        if (!a->stable) continue;
        a->peg = peg; a->unlock_pct = peg < -0.002f;
        a->mid = 1 + peg; a->price = tick_round(a, a->mid);
        add_news(i, peg < 0 ? -1 : 1, peg < 0 ? "%s loses its peg: trades at %.3f" : "%s back on its $1 peg", a->tk, 1 + peg);
        return 1;
    }
    return 0;
}

void admin_coin(int ai, int kind, float x) {
    Asset *a = &G.a[ai];
    if (kind == 3) { a->hype = x; a->hype_up = x > 0; recompute_fair(a); return; }
    if (kind == 0) { a->supply *= 1 + x; add_news(ai, -1, "%s token unlock: supply up %.0f%%", a->tk, x * 100); }
    else if (kind == 1) { a->inflation *= 0.5f; a->adoption *= 1.04f; add_news(ai, 1, "%s halving: new supply cut in half", a->tk); }
    else { a->supply *= 1 - x; add_news(ai, 1, "%s burns %.1f%% of its supply", a->tk, x * 100); }
    float old = a->fair; recompute_fair(a);
    gap(a, 0.5f * logf(a->fair / old) - (kind == 0 ? x * 0.3f : 0));
}

static void move_yields(float d2, float d10, float dhy) {
    Macro *m = &G.m;
    float o2 = m->y2, o10 = m->y10, ohy = m->hy;
    m->y2 = clampf(m->y2 + d2, 0.0005f, 0.25f);
    m->y10 = clampf(m->y10 + d10, 0.0005f, 0.25f);
    m->hy = clampf(m->hy + dhy, 0.015f, 0.25f);
    d2 = m->y2 - o2; d10 = m->y10 - o10; dhy = m->hy - ohy;
    for (int i = bond0(); i < etf0(); i++) {
        Asset *a = &G.a[i];
        if (!a->bond) continue;
        float dy;
        switch (a->sector) {
            case SEC_B_GOV2:  dy = d2; break;
            case SEC_B_GOV10: case SEC_B_INFL: dy = d10; break;   /* inflation-linked: real yields move with the 10-year */
            case SEC_B_BILL:  dy = d2; break;
            case SEC_B_GOV30: dy = d10 + 0.35f * (d10 - d2); break;
            case SEC_B_MUNI:  dy = 0.75f * d10 + 0.05f * dhy; break;
            default:          dy = 0.5f * (d2 + d10) + dhy;
        }
        a->fair *= expf(-bond_duration(a) * dy);
    }
}

/* yields move a little every hour; stocks up = yields up, spreads tighter */
static void rates_hourly(float zm) {
    Macro *m = &G.m;
    float s = sqrtf(m->hm) / sqrtf((float)HOURS_PER_DAY);
    float d2 = rnd_gauss() * 0.0005f * s + zm * 0.00004f;
    float d10 = rnd_gauss() * 0.0005f * s + zm * 0.00008f;
    float dhy = rnd_gauss() * 0.0004f * s - zm * 0.00025f * sqrtf(m->hm);
    move_yields(d2, d10, dhy);
    /* bond funds earn their yield by the hour */
    for (int i = bond0(); i < etf0(); i++) {
        Asset *a = &G.a[i];
        if (!a->bond) continue;
        float carry = bond_yield(a) / TICKS_PER_YEAR;
        float loss = a->sector == SEC_B_HY ? m->hy * 0.2f / TICKS_PER_YEAR    /* expected defaults */
                   : a->sector == SEC_B_MUNI ? m->hy * 0.01f / TICKS_PER_YEAR : 0;
        a->fair *= expf(carry - loss);
    }
}

static void price_step(void) {
    float vm = vol_mult();
    float m_sd = vm * MKT_VOL / sqrtf(TICKS_PER_YEAR);
    float c_sd = vm * CRYPTO_VOL / sqrtf(TICKS_PER_YEAR);
    float zm = rnd_gauss(), zc = rnd_gauss();
    float mshock = sqrtf(G.m.hm) * zm * m_sd + G.m.sentiment * 0.04f / TICKS_PER_YEAR;
    float cshock = sqrtf(G.m.hc) * zc * c_sd + G.m.c_sent * 0.3f / TICKS_PER_YEAR;
    G.m.hm = garch(G.m.hm, zm, 0.06f, 0.90f, 0.06f);
    G.m.hc = garch(G.m.hc, zc, 0.07f, 0.89f, 0.05f);
    float zs[NUM_STOCK_SECTORS];
    for (int s = 0; s < NUM_STOCK_SECTORS; s++) zs[s] = rnd_gauss();
    rates_hourly(zm);
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        a->flow = 0;
        if (a->halted) { if (!a->delisted) a->halted--; continue; }
        if (a->stable) {
            float p = 1.0f + a->peg + rnd_gauss() * (a->peg < -0.002f ? 0.002f : 0.0002f);
            a->mid = p > 0.01f ? p : 0.01f; a->price = tick_round(a, a->mid);
            continue;
        }
        if (is_fund(a)) {
            a->mid = a->fair * expf(rnd_gauss() * (a->etf ? 0.0001f : 0.0003f));
            a->price = tick_round(a, a->mid);
            if (a->price > a->hi) a->hi = a->price;
            if (a->price < a->lo) a->lo = a->price;
            a->vol_today += a->adv / HOURS_PER_DAY * rnd_range(0.6f, 1.1f);
            continue;
        }
        /* half of yesterday's hour of impact fades */
        a->mid *= expf(-a->tmp_imp);
        a->tmp_imp = 0;
        float mv = a->crypto ? CRYPTO_VOL : MKT_VOL;
        float sys = a->beta * mv;
        float sect = a->crypto ? 0 : 0.45f * a->vol;          /* sector moves together */
        float idio2 = a->vol * a->vol - sys * sys - sect * sect;
        float idio = sqrtf(idio2 > 0.09f * a->vol * a->vol ? idio2 : 0.09f * a->vol * a->vol);
        float hsd = vm * idio * 0.6f / sqrtf(TICKS_PER_YEAR);   /* fundamentals and flow add the rest */
        float ssd = vm * sect / sqrtf(TICKS_PER_YEAR);
        /* a weak, wandering pull: the anchor itself drifts away from fair value */
        float kp = a->crypto ? (a->sector == SEC_C_MEME ? 0.0006f : 0.0015f) : 0.003f;
        float pull = kp * (logf(a->fair / a->mid) + a->drift_gap);
        float skew = -(a->mm_recent / a->adv) * (a->vol / sqrtf((float)DAYS_PER_YEAR)) * 0.5f;
        a->mm_recent *= 0.85f;
        /* occasional fat tails, and idiosyncratic volatility streaks */
        float z = rnd_gauss();
        if (rnd_f() < 0.004f) z *= 4;
        float zi = z;
        z *= sqrtf(a->h);
        a->h = garch(a->h, zi, 0.05f, 0.91f, 0.04f);
        float lr = a->beta * (a->crypto ? cshock : mshock) + hsd * z + pull + skew + 0.4f * a->mom;
        if (!a->crypto && a->sector < NUM_STOCK_SECTORS) lr += ssd * sqrtf(G.m.hm) * zs[a->sector];
        if (a->sector == SEC_ENERGY) lr += 0.3f * drv_oil_ret;   /* energy follows crude */
        if (a->pead) lr += a->pead * (1.0f / 10000 / 140);        /* post-earnings drift, ~20 trading days */
        float drop = 0;
        if (G.m.flash == 2 && !a->crypto) {                       /* a flash crash: down hard, most of it back next hour */
            drop = rnd_range(0.04f, 0.09f) * clampf(a->beta, 0.5f, 1.6f);
            a->tmp_imp -= 0.7f * drop;
        }
        a->mom = 0.97f * a->mom + 0.03f * (lr - pull);
        lr -= drop;                                               /* not counted as momentum */
        a->mid *= expf(lr);
        if (a->mid < 1e-7f) a->mid = 1e-7f;
        a->price = tick_round(a, a->mid);
        if (a->price > a->hi) a->hi = a->price;
        if (a->price < a->lo) a->lo = a->price;
        a->last_ret = lr;
        /* background volume from the wider market */
        a->vol_today += a->adv / HOURS_PER_DAY * rnd_range(0.6f, 1.1f) * (0.6f + 0.4f * sqrtf(G.m.hm));
    }
}

static void retail_flow(void) {
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->halted || a->stable) continue;
        if (rnd_f() < 0.5f) continue;
        float bias = 0.5f + (a->crypto ? G.m.c_sent : G.m.sentiment) * 0.05f;
        if (a->last_news >= G.day - 1) bias += a->news_sig > 0 ? 0.1f : -0.1f;
        bool buy = rnd_f() < bias;
        float q = a->adv / HOURS_PER_DAY * 0.05f * expf(rnd_gauss() * 0.7f);
        float avg;
        execute(OWNER_RETAIL, i, buy ? SIDE_BUY : SIDE_SELL, lot_round(a, q), 0, &avg);
    }
}

static void check_alerts(void) {
    for (int k = 0; k < MAX_ALERTS; k++) {
        Alert *al = &G.alerts[k];
        if (!al->active) continue;
        Asset *a = &G.a[al->asset];
        if (al->above ? a->price >= al->price : a->price <= al->price) {
            char ps[16]; fmt_price(ps, a->price);
            snprintf(EV.msg, sizeof EV.msg, "ALERT: %s is %s %s", a->tk, al->above ? "up at" : "down at", ps);
            EV.flags |= EV_PAUSE;
            al->active = 0;
            game_sfx(SFX_ALERT);
        }
    }
}

static void sim_tick_body(void);
void sim_tick(void) { sim_tick_body(); index_chain(); }
static void sim_tick_body(void) {
    if (G.hour == 0) {
        for (int i = 0; i < G.nassets; i++) { Asset *a = &G.a[i]; a->open = a->hi = a->lo = a->price; }
    }
    if (G.frozen) {                   /* admin freeze: the clock runs, prices and orders wait */
        G.hour++;
        if (G.hour >= HOURS_PER_DAY) { G.hour = 0; end_of_day(); }
        return;
    }
    drv_tick();
    if (G.m.flash) G.m.flash--;
    else if (G.nstocks && rnd_f() < 1.0f / (DAYS_PER_YEAR * HOURS_PER_DAY * 1.5f)) {
        G.m.flash = 2;
        G.m.hm *= 2;
        add_news(NO_ASSET, -1, "Flash crash: stocks plunge in minutes as buyers vanish");
        snprintf(EV.msg, sizeof EV.msg, "Flash crash! Spreads are wide and the book is thin");
        EV.flags |= EV_PAUSE;
    }
    price_step();
    float p = rnd_f();
    if (!CFG.f_news) { }
    else if (p < 0.06f) { if (G.nstocks) company_news(); }
    else if (p < 0.07f) { if (G.nstocks) sector_news(); }
    else if (p < 0.095f && n_coins() > 1 && CFG.f_crypto) crypto_news();
    retail_flow();
    brokers_tick();
    process_orders();
    check_alerts();
    etf_update();
    for (int w = 0; w <= G.nbrokers; w++) if (G.acc[w].active) margin_check(w);
    drv_margin_check();
    G.hour++;
    if (G.hour >= HOURS_PER_DAY) { G.hour = 0; end_of_day(); }
}

/* ---------- corporate life: debt crises, bankruptcies, takeovers, IPOs ---------- */
int asset_listed(int ai) { return ai >= 0 && ai < G.nassets && !G.a[ai].delisted; }

static int player_exposed(int ai) {
    if (G.ppos[ai] != 0) return 1;
    for (int k = 0; k < MAX_OPTS; k++) if (G.opt[k].active && G.opt[k].asset == ai) return 1;
    return 0;
}

/* remove a stock from the exchange; every holder is paid (or pays) px */
static void delist(int ai, float px) {
    Asset *a = &G.a[ai];
    double before = index_value(0);
    for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].asset == ai) G.ord[i].active = 0;
    for (int w = 0; w <= G.nbrokers; w++) {
        Account *c = &G.acc[w];
        double q = pos_of(w, ai);
        float qavg = avg_of(w, ai);
        if (q == 0) continue;
        float pnl = (float)(((double)px - qavg) * q);
        c->cash += q * px;
        c->realized += pnl;
        pos_put(w, ai, 0, 0);
        if (w == OWNER_PLAYER) { log_player(ai, q > 0 ? SIDE_SELL : SIDE_COVER, 4, (float)q, px, pnl);
                                 tax_gain(ai, ai, pnl); review_fill(ai, a->tk, q, 0, pnl, fabs(q) * qavg); }
        if (c->whale_target == ai) { c->whale_target = -1; c->whale_days = 10; }
    }
    opt_settle_asset(ai, px);
    for (int k = 0; k < MAX_ALERTS; k++) if (G.alerts[k].asset == ai) G.alerts[k].active = 0;
    for (int k = 0; k < G.nwatch; k++) if (G.watch[k] == ai) { G.watch[k] = G.watch[--G.nwatch]; k--; }
    a->mm_inv = a->retail_pos = a->short_int = 0;
    a->mm_recent = a->tmp_imp = a->flow = 0;
    a->div_day = -1; a->distress = 0;
    a->delisted = 1; a->halted = 255;
    a->price = a->mid = px > 0 ? px : 0;
    a->relist_in = (int16_t)(10 + rnd_int(30));
    double after = index_value(0);
    if (before > 0 && after > 0) G.idx_base *= (float)(after / before);
}

void force_bankrupt(int ai) {
    Asset *a = &G.a[ai];
    if (!is_stock(a) || a->delisted) return;
    int mine = player_exposed(ai);
    add_news(ai, -1, "%s files for bankruptcy; shares cancelled", a->name);
    game_sfx(SFX_BANKRUPT);
    int sec = a->sector;
    delist(ai, 0);
    G.n_bankrupt++;
    /* contagion: lenders and rivals get marked down, and the sector turns jumpy for a while */
    int hit = 0;
    for (int i = 0; i < G.nstocks; i++) {
        Asset *s = &G.a[i];
        if (i == ai || s->delisted || s->sector != sec) continue;
        float lev = s->debt / (s->revenue > 1e-3f ? s->revenue : 1e-3f);
        gap(s, -rnd_range(0.01f, 0.03f) * (1 + clampf(lev, 0, 1)));
        s->drift_gap -= 0.02f;
        s->h = clampf(s->h * 1.6f, 0.25f, 10.0f);
        hit++;
    }
    G.m.sentiment = clampf(G.m.sentiment - 0.03f, -1, 1);
    G.m.hy = clampf(G.m.hy + 0.001f, 0.015f, 0.25f);
    if (hit) add_news(NO_ASSET, -1, "Contagion fears hit %s stocks after the bankruptcy", sector_name(sec));
    if (mine) {
        snprintf(EV.msg, sizeof EV.msg, "%s went bankrupt: your position is worth 0", a->tk);
        EV.flags |= EV_PAUSE;
    }
}

static void takeover(int ai) {
    Asset *a = &G.a[ai];
    int mine = player_exposed(ai);
    float px = tick_round(a, a->price * rnd_range(1.2f, 1.45f));
    char ps[16]; fmt_price(ps, px);
    add_news(ai, 1, "%s acquired for %s%s a share in cash", a->name, CUR, ps);
    delist(ai, px);
    if (mine) {
        snprintf(EV.msg, sizeof EV.msg, "%s bought out at %s%s: position cashed out", a->tk, CUR, ps);
        EV.flags |= EV_PAUSE;
    }
}

static void ipo(int ai) {
    double before = index_value(0);
    world_ipo_stock(ai);
    Asset *a = &G.a[ai];
    G.n_ipo++;
    double after = index_value(0);
    if (before > 0 && after > 0) G.idx_base *= (float)(after / before);
    char ps[16], cap[24]; fmt_price(ps, a->price); fmt_money(cap, (double)a->price * a->shares * 1e6);
    add_news(ai, 1, "IPO: %s (%s) lists at %s%s, worth %s", a->name, a->tk, CUR, ps, cap);
    snprintf(EV.msg, sizeof EV.msg, "New listing: %s (%s) at %s%s", a->tk, sector_name(a->sector), CUR, ps);
}

/* joining or leaving the index: the index funds must buy or sell, so the price moves first */
static void index_change(int ai, int join) {
    Asset *a = &G.a[ai];
    if (!G.netfs || a->delisted) return;
    gap(a, join ? rnd_range(0.015f, 0.035f) : -rnd_range(0.015f, 0.035f));
    a->last_news = (int16_t)G.day; a->news_sig = join ? 0.02f : -0.02f;
    add_news(ai, join ? 1 : -1, join ? "%s joins the MKT index; index funds must buy" : "%s dropped from the MKT index; index funds sell", a->tk);
}

void corp_daily(void) {
    for (int i = 0; i < G.nstocks; i++) {
        Asset *a = &G.a[i];
        if (!a->delisted && a->listed_day >= 0 && G.day - a->listed_day == 5) index_change(i, 1);
        if (a->delisted) {
            if (!CFG.f_ipo) continue;          /* the slot waits until IPOs are back on */
            if (--a->relist_in <= 0) ipo(i);
            continue;
        }
        if (a->distress > 0) {
            if (--a->distress > 0) continue;
            float survive = 0.4f + (a->margin > 0.02f ? 0.2f : 0) +
                            (G.m.phase == PH_EXPANSION || G.m.phase == PH_RECOVERY ? 0.1f : 0);
            if (rnd_f() < survive || !CFG.f_bankrupt) {
                a->shares *= rnd_range(2.0f, 3.5f);         /* debt swapped for new shares */
                a->debt *= 0.35f;
                a->margin = a->margin > a->base_margin * 0.5f ? a->margin : a->base_margin * 0.5f;
                float old = a->fair; recompute_fair(a);
                gap(a, 0.6f * logf(a->fair / old));
                add_news(i, 0, "%s agrees rescue deal; shareholders heavily diluted", a->name);
                index_change(i, 1);
            } else force_bankrupt(i);
            continue;
        }
        /* debt crisis hazard: heavy debt, losses and recessions raise it */
        float ebit = a->revenue * a->margin;
        float floor_e = a->revenue * 0.01f;
        float lev = a->debt / (ebit > floor_e ? ebit : floor_e);
        float h = 0.0002f * (1 + (lev > 2.5f ? (lev - 2.5f) * 0.6f : 0));
        if (a->margin < 0) h *= 3;
        if (G.m.phase == PH_CONTRACTION || G.m.phase == PH_TROUGH) h *= 2;
        if (h > 0.003f) h = 0.003f;
        if (a->listed_day >= 0 && G.day - a->listed_day < 60) h *= 0.2f;
        if (!CFG.f_bankrupt) h = 0;
        if (rnd_f() < h) {
            a->distress = (int16_t)(8 + rnd_int(15));
            a->margin -= 0.04f;
            a->debt *= 1.3f;
            float old = a->fair; recompute_fair(a);
            gap(a, 0.5f * logf(a->fair / old) - rnd_range(0.25f, 0.45f));
            a->last_news = (int16_t)G.day; a->news_sig = -0.4f;
            add_news(i, -1, "%s misses a debt payment; bankruptcy feared", a->name);
            index_change(i, 0);
            if (player_exposed(i)) {
                snprintf(EV.msg, sizeof EV.msg, "%s is in a debt crisis: it could go bankrupt", a->tk);
                EV.flags |= EV_PAUSE;
            }
        } else if (rnd_f() < 0.0001f && CFG.f_takeover) {
            takeover(i);
        }
    }
}

/* ---------- splits: keep prices readable ---------- */
/* f > 1: f-for-1 split (more units, lower price); f < 1: reverse split */
static void apply_split(int ai, double f) {
    Asset *a = &G.a[ai];
    float ff = (float)f, inv = (float)(1.0 / f);
    a->price *= inv; a->mid *= inv; a->fair *= inv; a->prev_close *= inv;
    a->open *= inv; a->hi *= inv; a->lo *= inv;
    a->est_eps *= inv; a->last_eps *= inv; a->div_amt *= inv; a->etf_ref *= inv;
    if (a->crypto) a->supply *= ff; else a->shares *= ff;
    a->adv *= ff; a->vol_today *= ff; a->mm_recent *= ff; a->flow *= ff;
    a->mm_inv *= f; a->retail_pos *= f; a->short_int *= f;
    a->price = tick_round(a, a->price);
    a->h_base -= (float)log(f);         /* every past close divides by f */
    int dv = (int)lrint(log2(f) * 6);
    for (int k = 0; k < HIST; k++)
        if (a->h_v[k]) { int v = a->h_v[k] + dv; a->h_v[k] = (uint8_t)(v < 1 ? 1 : v > 255 ? 255 : v); }
    for (int w = 0; w <= G.nbrokers; w++) { double q = pos_of(w, ai); if (q != 0) pos_put(w, ai, q * f, avg_of(w, ai) * inv); }
    for (int i = 0; i < MAX_ORDERS; i++) {
        Order *o = &G.ord[i];
        if (!o->active || o->asset != ai) continue;
        o->qty *= ff; o->price *= inv; o->stop *= inv; o->ref *= inv; o->sl *= inv; o->tp *= inv;
    }
    for (int k = 0; k < MAX_ALERTS; k++) if (G.alerts[k].asset == ai) G.alerts[k].price *= inv;
    for (int k = 0; k < MAX_OPTS; k++) {
        OptPos *o = &G.opt[k];
        if (o->active && o->asset == ai) { o->strike *= inv; o->qty *= ff; o->cost *= inv; }
    }
    a->split_factor *= f;
    if (G.ppos[ai] != 0 || opt_held(ai)) journal_event(ai, f > 1 ? "split" : "reverse split", ff);
}

void split_check(void) {
    if (!CFG.f_splits) return;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->stable || a->delisted || is_fund(a)) continue;
        if (a->split_factor == 0) a->split_factor = 1;
        if (!a->crypto) {
            if (a->price > MAX_STOCK_PRICE) {
                apply_split(i, 10);
                add_news(i, 1, "%s splits its shares 10-for-1", a->name);
            }
        } else if (a->price > MAX_COIN_PRICE) {
            apply_split(i, 10);
            add_news(i, 0, "%s redenominates: 10 new coins per old", a->tk);
        } else if (a->price < MIN_COIN_PRICE && a->price > 0) {
            apply_split(i, 0.01);
            add_news(i, 0, "%s redenominates: 1 new coin per 100 old", a->tk);
        }
    }
}

/* ---------- admin ---------- */
void admin_news(int asset, int sector, int scope, float pct, const char *headline) {
    /* scope: 0 asset, 1 sector, 2 stock market, 3 crypto */
    float f = logf(1 + pct / 100.0f);
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->stable) continue;
        if (is_fund(a)) continue;
        bool hit = (scope == 0 && i == asset) || (scope == 1 && a->sector == sector && !a->crypto) ||
                   (scope == 2 && !a->crypto) || (scope == 3 && a->crypto);
        if (!hit) continue;
        if (a->crypto) a->adoption *= expf(f); else a->revenue *= expf(f);
        float old = a->fair; recompute_fair(a);
        float lg = 0.6f * logf(a->fair / old);
        gap(a, lg);
        a->last_news = G.day; a->news_sig = lg;
    }
    add_news(scope == 0 ? asset : NO_ASSET, pct >= 0 ? 1 : -1, "%s", headline);
    G.cheated = 1;
}

int admin_ipo(void) {
    for (int i = 0; i < G.nstocks; i++) if (G.a[i].delisted) { ipo(i); return i; }
    return -1;
}

void force_takeover(int ai, float premium_pct) {
    Asset *a = &G.a[ai];
    if (!is_stock(a) || a->delisted) return;
    int mine = player_exposed(ai);
    float px = tick_round(a, a->price * (1 + premium_pct / 100));
    char ps[16]; fmt_price(ps, px);
    add_news(ai, 1, "%s acquired for %s%s a share in cash", a->name, CUR, ps);
    delist(ai, px);
    if (mine) { snprintf(EV.msg, sizeof EV.msg, "%s bought out at %s%s: position cashed out", a->tk, CUR, ps); EV.flags |= EV_PAUSE; }
}

void force_split(int ai, double f) {
    if (is_fund(&G.a[ai])) return;
    apply_split(ai, f);
    if (f >= 1) add_news(ai, 0, "%s splits %g-for-1", G.a[ai].tk, f);
    else add_news(ai, 0, "%s reverse split: 1 for %g", G.a[ai].tk, 1 / f);
}

void force_crisis(int ai) {
    Asset *a = &G.a[ai];
    if (!is_stock(a) || a->delisted || a->distress) return;
    a->distress = (int16_t)(8 + rnd_int(15));
    a->margin -= 0.04f;
    a->debt *= 1.3f;
    float old = a->fair; recompute_fair(a);
    gap(a, 0.5f * logf(a->fair / old) - rnd_range(0.25f, 0.45f));
    a->last_news = (int16_t)G.day; a->news_sig = -0.4f;
    add_news(ai, -1, "%s misses a debt payment; bankruptcy feared", a->name);
    index_change(ai, 0);
}

void force_pump(int ai, float pct) {
    Asset *a = &G.a[ai];
    gap(a, logf(1 + pct / 100.0f));
    a->last_news = G.day; a->news_sig = logf(1 + pct / 100.0f);
    add_news(ai, pct > 0 ? 1 : -1, pct > 0 ? "Coordinated pump hits %s" : "Coordinated dump hits %s", a->tk);
    G.cheated = 1;
}
