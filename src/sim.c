/* Simulation clock: hourly price formation, news, earnings, macro cycle. */
#include <string.h>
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
    if (asset < G.nassets && (G.acc[0].pos[asset] != 0 || opt_held(asset))) game_sfx(SFX_NEWS);
}

void recompute_fair(Asset *a) {
    if (a->stable) { a->fair = 1.0f; return; }
    if (a->crypto) {
        float f = a->adoption / a->supply * (1.0f + 0.6f * G.m.c_sent);
        a->fair = f > 1e-7f ? f : 1e-7f;
        return;
    }
    /* enterprise value from operating profit, minus debt, with a sales floor */
    float mult = 12.0f + a->growth * 50.0f - (G.m.rate - 0.03f) * 120.0f + G.m.sentiment * 2.0f;
    mult = clampf(mult, 4.0f, 45.0f);
    float ebit = a->revenue * a->margin;
    float ev = ebit > 0 ? ebit * mult : a->revenue * 0.3f;
    float eqv = ev - a->debt * 0.8f;
    float floor_v = a->revenue * 0.25f;
    float f = (eqv > floor_v ? eqv : floor_v) / a->shares;
    a->fair = f > 0.05f ? f : 0.05f;
}

double index_value(int crypto) {
    double v = 0;
    for (int i = 0; i < G.nassets; i++) {
        const Asset *a = &G.a[i];
        if (a->crypto != crypto || a->stable || a->delisted) continue;
        v += (double)a->price * (crypto ? a->supply : a->shares);
    }
    return v;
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
    add_news(255, good ? 1 : -1, "%s", buf);
}

static void crypto_news(void) {
    int nc = G.nassets - G.nstocks;
    if (nc <= 1) return;
    if (rnd_f() < 0.2f) {
        bool good = rnd_f() < 0.5f + 0.2f * G.m.c_sent;
        float d = good ? rnd_range(0.15f, 0.3f) : -rnd_range(0.15f, 0.3f);
        G.m.c_sent = clampf(G.m.c_sent + d, -1, 1);
        for (int i = G.nstocks; i < G.nassets; i++) if (!G.a[i].stable) {
            Asset *a = &G.a[i]; float old = a->fair; recompute_fair(a);
            gap(a, 0.5f * logf(a->fair / old) * a->beta);
        }
        add_news(255, good ? 1 : -1, good ? "Crypto: regulators approve spot crypto funds" : "Crypto: major regulator announces crackdown");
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
    if (a->crypto || a->delisted || (a->listed_day >= 0 && G.day - a->listed_day < 20)) return;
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
    char as[16], es[16]; fmt_price(as, actual); fmt_price(es, est);
    add_news(ai, surprise >= 0 ? 1 : -1, "%s EPS %s vs %s est: %s %+.0f%%", a->tk, as, es,
             surprise >= 0.02f ? "beat" : surprise <= -0.02f ? "miss" : "inline", surprise * 100);
    a->last_eps = actual;
    a->est_eps = quarter_eps(a) * (1 + a->growth / 4) * (1 + rnd_gauss() * 0.03f);
    if (a->payout > 0 && actual > 0) {
        a->div_amt = actual * a->payout;
        a->div_day = G.day + 10;
        char ds[16]; fmt_price(ds, a->div_amt);
        add_news(ai, 0, "%s declares %s%s dividend, ex-date in 2 wks", a->tk, CUR, ds);
    }
}

static void pay_dividend(int ai) {
    Asset *a = &G.a[ai];
    float d = a->div_amt;
    for (int w = 0; w <= G.nbrokers; w++) {
        Account *c = &G.acc[w];
        if (c->pos[ai] == 0) continue;
        double amt = (double)c->pos[ai] * d;     /* shorts owe it */
        c->cash += amt;
        if (w == OWNER_PLAYER) {
            log_player(ai, c->pos[ai] > 0 ? SIDE_BUY : SIDE_SHORT, 1, c->pos[ai], d, 0);
            char m[20]; fmt_money(m, amt);
            snprintf(EV.msg, sizeof EV.msg, "Dividend %s: %s %s", a->tk, amt >= 0 ? "received" : "owed", m);
        }
    }
    a->mid -= d; if (a->mid < 0.01f) a->mid = 0.01f;
    a->price = tick_round(a, a->mid);
    a->div_day = -1;
}

/* ---------- macro ---------- */
static const float PH_GDP[NUM_PHASES]  = { 0.032f, 0.015f, -0.02f, -0.008f, 0.025f };
static const float PH_INF[NUM_PHASES]  = { 0.030f, 0.042f, 0.022f, 0.012f, 0.020f };
static const float PH_SENT[NUM_PHASES] = { 0.4f, 0.2f, -0.5f, -0.4f, 0.3f };

static void macro_daily(void) {
    Macro *m = &G.m;
    if (--m->phase_left <= 0) {
        m->phase = (m->phase + 1) % NUM_PHASES;
        static const int lo[] = { 250, 40, 100, 30, 120 }, hi[] = { 600, 90, 220, 70, 250 };
        m->phase_left = lo[m->phase] + rnd_int(hi[m->phase] - lo[m->phase]);
        add_news(255, m->phase == PH_EXPANSION || m->phase == PH_RECOVERY ? 1 : (m->phase == PH_PEAK ? 0 : -1),
                 "Economists: economy enters %s phase", phase_name(m->phase));
    }
    m->gdp += (PH_GDP[m->phase] - m->gdp) * 0.02f + rnd_gauss() * 0.0008f;
    m->infl += (PH_INF[m->phase] - m->infl) * 0.015f + rnd_gauss() * 0.0006f;
    m->unemp = clampf(m->unemp + (0.045f - m->unemp) * 0.01f - (m->gdp - 0.02f) * 0.01f + rnd_gauss() * 0.0004f, 0.025f, 0.12f);
    m->sentiment = clampf(m->sentiment + (PH_SENT[m->phase] - m->sentiment) * 0.03f + rnd_gauss() * 0.025f, -1, 1);

    /* scheduled releases */
    if (G.day % 21 == 7)
        add_news(255, m->gdp > 0.015f ? 1 : -1, "Jobs report: unemployment %.1f%%, GDP %+.1f%%", m->unemp * 100, m->gdp * 100);
    if (G.day % 42 == 20) {
        float taylor = 0.01f + m->infl + 0.5f * (m->infl - 0.02f) + 0.5f * (m->gdp - 0.02f);
        float d = clampf(roundf((taylor - m->rate) / 0.0025f) * 0.0025f, -0.005f, 0.005f);
        if (m->rate + d < 0.0025f) d = 0.0025f - m->rate;
        m->rate += d;
        if (fabsf(d) < 0.001f) add_news(255, 0, "Central bank holds rates at %.2f%%", m->rate * 100);
        else add_news(255, d < 0 ? 1 : -1, "Central bank %s rates %.2f%% to %.2f%%", d > 0 ? "hikes" : "cuts", fabsf(d) * 100, m->rate * 100);
        /* rates reprice every stock */
        for (int i = 0; i < G.nstocks; i++) {
            Asset *a = &G.a[i]; float old = a->fair; recompute_fair(a);
            gap(a, 0.5f * logf(a->fair / old));
        }
    }
    /* crypto cycle */
    if (--m->c_left <= 0) {
        m->c_bull = !m->c_bull;
        m->c_left = m->c_bull ? 120 + rnd_int(250) : 80 + rnd_int(200);
        add_news(255, m->c_bull ? 1 : -1, m->c_bull ? "Crypto: analysts call the start of a bull cycle" : "Crypto: winter is coming, say traders");
    }
    m->c_sent = clampf(m->c_sent + ((m->c_bull ? 0.55f : -0.45f) - m->c_sent) * 0.02f + rnd_gauss() * 0.04f, -1, 1);
}

/* ---------- end of day ---------- */
static void end_of_day(void) {
    /* bars & indices */
    int hp = G.hist_pos;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        bar_set(a, hp, a->open, a->hi, a->lo, a->price, a->vol_today);
    }
    G.idx_hist[hp] = G.idx_base > 0 ? (float)(1000.0 * index_value(0) / G.idx_base) : 0;
    G.cidx_hist[hp] = G.cidx_base > 0 ? (float)(1000.0 * index_value(1) / G.cidx_base) : 0;
    G.eq_hist[hp] = equity_of(0);
    G.hist_pos = (hp + 1) % HIST;
    if (G.hist_n < HIST) G.hist_n++;
    if (G.eq_hist[hp] > G.peak_eq) G.peak_eq = G.eq_hist[hp];

    Macro *m = &G.m;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->stable) continue;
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
    }
    /* earnings and dividends */
    for (int i = 0; i < G.nstocks; i++) {
        Asset *a = &G.a[i];
        if ((G.day + a->earn_off) % EARN_PERIOD == 0 && CFG.f_earnings && !G.frozen) force_earnings(i);
        if (a->div_day >= 0 && a->div_day <= G.day && !G.frozen) pay_dividend(i);   /* waits out a freeze */
    }
    /* interest and borrow fees */
    for (int w = 0; w <= G.nbrokers; w++) {
        Account *c = &G.acc[w];
        if (!c->active) continue;
        double fc = free_cash(w);
        if (fc > 0) c->cash += fc * (m->rate - 0.01f > 0 ? m->rate - 0.01f : 0) / DAYS_PER_YEAR;
        double fee = 0;
        for (int i = 0; i < G.nassets; i++) if (c->pos[i] < 0) {
            Asset *a = &G.a[i];
            float flt = (a->crypto ? a->supply : a->shares) * 1e6f;
            float rate = 0.01f + 0.25f * clampf(a->short_int / flt * 20.0f, 0, 4);
            fee += -(double)c->pos[i] * a->price * rate / DAYS_PER_YEAR;
        }
        c->cash -= fee; c->fees += fee;
    }
    opt_expire();
    if (!G.frozen) { corp_daily(); split_check(); }

    /* day orders expire */
    int expired = 0;
    for (int i = 0; i < MAX_ORDERS; i++) {
        Order *o = &G.ord[i];
        if (o->active && !o->gtc) { o->active = 0; if (o->owner == OWNER_PLAYER) expired++; }
    }
    if (expired) snprintf(EV.msg, sizeof EV.msg, "%d day order%s expired at the close", expired, expired > 1 ? "s" : "");

    if (!G.frozen) { macro_daily(); brokers_daily(); }
    journal_day();
    G.acc[0].eq_prev = equity_of(0);       /* "today" starts again for the player */

    G.day++;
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
static void price_step(void) {
    float vm = vol_mult();
    float m_sd = vm * MKT_VOL / sqrtf(TICKS_PER_YEAR);
    float c_sd = vm * CRYPTO_VOL / sqrtf(TICKS_PER_YEAR);
    float mshock = rnd_gauss() * m_sd + G.m.sentiment * 0.04f / TICKS_PER_YEAR;
    float cshock = rnd_gauss() * c_sd + G.m.c_sent * 0.3f / TICKS_PER_YEAR;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        a->flow = 0;
        if (a->halted) { if (!a->delisted) a->halted--; continue; }
        if (a->stable) { a->mid = 1.0f; a->price = tick_round(a, 1.0f + rnd_gauss() * 0.0002f); continue; }
        /* half of yesterday's hour of impact fades */
        a->mid *= expf(-a->tmp_imp);
        a->tmp_imp = 0;
        float mv = a->crypto ? CRYPTO_VOL : MKT_VOL;
        float sys = a->beta * mv;
        float idio2 = a->vol * a->vol - sys * sys;
        float idio = sqrtf(idio2 > 0.09f * a->vol * a->vol ? idio2 : 0.09f * a->vol * a->vol);
        float hsd = vm * idio * 0.8f / sqrtf(TICKS_PER_YEAR);   /* fundamentals and flow add the rest */
        float kp = a->crypto ? (a->sector == SEC_C_MEME ? 0.0008f : 0.002f) : 0.005f;
        float pull = kp * logf(a->fair / a->mid);
        float skew = -(a->mm_recent / a->adv) * (a->vol / sqrtf((float)DAYS_PER_YEAR)) * 0.5f;
        a->mm_recent *= 0.85f;
        /* occasional fat tails */
        float z = rnd_gauss();
        if (rnd_f() < 0.004f) z *= 4;
        float lr = a->beta * (a->crypto ? cshock : mshock) + hsd * z + pull + skew;
        a->mid *= expf(lr);
        if (a->mid < 1e-7f) a->mid = 1e-7f;
        a->price = tick_round(a, a->mid);
        if (a->price > a->hi) a->hi = a->price;
        if (a->price < a->lo) a->lo = a->price;
        a->last_ret = lr;
        /* background volume from the wider market */
        a->vol_today += a->adv / HOURS_PER_DAY * rnd_range(0.6f, 1.1f);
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

void sim_tick(void) {
    if (G.hour == 0) {
        for (int i = 0; i < G.nassets; i++) { Asset *a = &G.a[i]; a->open = a->hi = a->lo = a->price; }
    }
    if (G.frozen) {                   /* admin freeze: the clock runs, prices and orders wait */
        G.hour++;
        if (G.hour >= HOURS_PER_DAY) { G.hour = 0; end_of_day(); }
        return;
    }
    price_step();
    float p = rnd_f();
    if (!CFG.f_news) { }
    else if (p < 0.06f) { if (G.nstocks) company_news(); }
    else if (p < 0.07f) { if (G.nstocks) sector_news(); }
    else if (p < 0.095f && G.nassets > G.nstocks + 1 && CFG.f_crypto) crypto_news();
    retail_flow();
    brokers_tick();
    process_orders();
    check_alerts();
    for (int w = 0; w <= G.nbrokers; w++) if (G.acc[w].active) margin_check(w);
    G.hour++;
    if (G.hour >= HOURS_PER_DAY) { G.hour = 0; end_of_day(); }
}

/* ---------- corporate life: debt crises, bankruptcies, takeovers, IPOs ---------- */
int asset_listed(int ai) { return ai >= 0 && ai < G.nassets && !G.a[ai].delisted; }

static int player_exposed(int ai) {
    if (G.acc[0].pos[ai] != 0) return 1;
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
        double q = c->pos[ai];
        if (q == 0) continue;
        float pnl = (float)(((double)px - c->avg[ai]) * q);
        c->cash += q * px;
        c->realized += pnl;
        c->pos[ai] = 0; c->avg[ai] = 0;
        if (w == OWNER_PLAYER) log_player(ai, q > 0 ? SIDE_SELL : SIDE_COVER, 4, (float)q, px, pnl);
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
    if (a->crypto || a->delisted) return;
    int mine = player_exposed(ai);
    add_news(ai, -1, "%s files for bankruptcy; shares cancelled", a->name);
    game_sfx(SFX_BANKRUPT);
    delist(ai, 0);
    G.n_bankrupt++;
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

void corp_daily(void) {
    for (int i = 0; i < G.nstocks; i++) {
        Asset *a = &G.a[i];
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
    a->est_eps *= inv; a->last_eps *= inv; a->div_amt *= inv;
    if (a->crypto) a->supply *= ff; else a->shares *= ff;
    a->adv *= ff; a->vol_today *= ff; a->mm_recent *= ff; a->flow *= ff;
    a->mm_inv *= f; a->retail_pos *= f; a->short_int *= f;
    a->price = tick_round(a, a->price);
    int32_t dc = (int32_t)lrint(log(f) * 65536);
    int dv = (int)lrint(log2(f) * 1024);
    for (int k = 0; k < HIST; k++) {
        a->h_c[k] -= dc;
        if (a->h_v[k]) { int v = a->h_v[k] + dv; a->h_v[k] = (uint16_t)(v < 1 ? 1 : v > 65535 ? 65535 : v); }
    }
    for (int w = 0; w <= G.nbrokers; w++) { G.acc[w].pos[ai] *= f; G.acc[w].avg[ai] *= inv; }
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
    if (G.acc[0].pos[ai] != 0 || opt_held(ai)) journal_event(ai, f > 1 ? "split" : "reverse split", ff);
}

void split_check(void) {
    if (!CFG.f_splits) return;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (a->stable || a->delisted) continue;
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
        bool hit = (scope == 0 && i == asset) || (scope == 1 && a->sector == sector && !a->crypto) ||
                   (scope == 2 && !a->crypto) || (scope == 3 && a->crypto);
        if (!hit) continue;
        if (a->crypto) a->adoption *= expf(f); else a->revenue *= expf(f);
        float old = a->fair; recompute_fair(a);
        float lg = 0.6f * logf(a->fair / old);
        gap(a, lg);
        a->last_news = G.day; a->news_sig = lg;
    }
    add_news(scope == 0 ? asset : 255, pct >= 0 ? 1 : -1, "%s", headline);
    G.cheated = 1;
}

int admin_ipo(void) {
    for (int i = 0; i < G.nstocks; i++) if (G.a[i].delisted) { ipo(i); return i; }
    return -1;
}

void force_takeover(int ai, float premium_pct) {
    Asset *a = &G.a[ai];
    if (a->crypto || a->delisted) return;
    int mine = player_exposed(ai);
    float px = tick_round(a, a->price * (1 + premium_pct / 100));
    char ps[16]; fmt_price(ps, px);
    add_news(ai, 1, "%s acquired for %s%s a share in cash", a->name, CUR, ps);
    delist(ai, px);
    if (mine) { snprintf(EV.msg, sizeof EV.msg, "%s bought out at %s%s: position cashed out", a->tk, CUR, ps); EV.flags |= EV_PAUSE; }
}

void force_split(int ai, double f) {
    apply_split(ai, f);
    if (f >= 1) add_news(ai, 0, "%s splits %g-for-1", G.a[ai].tk, f);
    else add_news(ai, 0, "%s reverse split: 1 for %g", G.a[ai].tk, 1 / f);
}

void force_crisis(int ai) {
    Asset *a = &G.a[ai];
    if (a->crypto || a->delisted || a->distress) return;
    a->distress = (int16_t)(8 + rnd_int(15));
    a->margin -= 0.04f;
    a->debt *= 1.3f;
    float old = a->fair; recompute_fair(a);
    gap(a, 0.5f * logf(a->fair / old) - rnd_range(0.25f, 0.45f));
    a->last_news = (int16_t)G.day; a->news_sig = -0.4f;
    add_news(ai, -1, "%s misses a debt payment; bankruptcy feared", a->name);
}

void force_pump(int ai, float pct) {
    Asset *a = &G.a[ai];
    gap(a, logf(1 + pct / 100.0f));
    a->last_news = G.day; a->news_sig = logf(1 + pct / 100.0f);
    add_news(ai, pct > 0 ? 1 : -1, pct > 0 ? "Coordinated pump hits %s" : "Coordinated dump hits %s", a->tk);
    G.cheated = 1;
}
