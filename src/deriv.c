/* Futures on the PX index, oil and gold, and four currency pairs.
 *
 * Futures: one contract month at a time (FUT_CYCLE trading days). The price
 * is the spot carried to expiry, F = S * exp((r - y) * T), where y is what
 * holding the underlying earns: the index's dividends, oil's convenience
 * yield (high when oil is scarce, so the curve slopes down), gold's lease
 * rate. Positions are settled to cash every close (variation margin), and
 * at expiry they settle at spot and roll into the next month if Settings
 * say so.
 *
 * Currencies: each foreign central bank has its own policy rate, drifting
 * after the US rate and moving in 0.25% steps. A currency gains when its
 * rate rises against the US rate, and holding the higher-yielding side of a
 * pair earns the gap every day (carry). Spot leans back toward a long-run
 * fair rate.
 *
 * Margin: each position locks an initial margin; if equity falls below 75%
 * of the margin held, the largest positions are closed. */
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "game.h"
#include "settings.h"

float drv_oil_ret;

const char *const DRV_TK[NUM_DRV] = { "PX", "OIL", "GOLD", "EURUSD", "GBPUSD", "USDJPY", "AUDUSD" };
static const float MULT[NUM_DRV]   = { 50, 100, 10, 1, 1, 1, 1 };        /* dollars (or units) per point */
static const float SPREAD[NUM_DRV] = { 0.0002f, 0.0003f, 0.0002f, 0.00005f, 0.00007f, 0.00006f, 0.00008f };
static const float IM[NUM_DRV]     = { 0.08f, 0.12f, 0.08f, 0.04f, 0.04f, 0.04f, 0.05f };
static const float FXVOL[NUM_DRV]  = { 0, 0, 0, 0.07f, 0.08f, 0.09f, 0.10f };
static const float FXRATE0[NUM_DRV] = { 0, 0, 0, 0.030f, 0.040f, 0.002f, 0.035f };   /* each bank's neutral rate */
#define DT (1.0f / (DAYS_PER_YEAR * HOURS_PER_DAY))


static int is_fut(int i) { return i < NUM_FUT; }
static float px_spot(void) { return G.idx_base > 0 ? (float)(1000.0 * index_value(0) / G.idx_base) : 1000; }

int find_drv(const char *tk) {
    char u[12]; int n = 0;
    for (; *tk && n < 11; tk++) if (*tk != '/') u[n++] = (char)(*tk >= 'a' && *tk <= 'z' ? *tk - 32 : *tk);
    u[n] = 0;
    for (int i = 0; i < NUM_DRV; i++) if (!strcmp(u, DRV_TK[i])) return i;
    if (!strcmp(u, "EUR")) return D_EUR;
    if (!strcmp(u, "GBP")) return D_GBP;
    if (!strcmp(u, "JPY")) return D_JPY;
    if (!strcmp(u, "AUD")) return D_AUD;
    return -1;
}

int drv_days_left(void) { return FUT_CYCLE - G.day % FUT_CYCLE; }

float drv_price(int i) {
    Drv *d = &G.d[i];
    float s = i == D_PX ? px_spot() : d->spot;
    if (!is_fut(i)) return s;
    float t = (drv_days_left() - (float)G.hour / HOURS_PER_DAY) / DAYS_PER_YEAR;
    if (t < 0) t = 0;
    return s * expf((G.m.rate - d->carry) * t);
}

float drv_fill_price(int i, int buy) {
    float p = drv_price(i);
    return p * (buy ? 1 + SPREAD[i] : 1 - SPREAD[i]);
}

/* dollars made by q units going from one price to another (USD/JPY pays out in yen) */
double drv_pnl(int i, double q, double from, double to) {
    double v = q * MULT[i] * (to - from);
    return i == D_JPY ? (to > 0 ? v / to : 0) : v;
}

double drv_notional(int i, double q, float px) {
    q = fabs(q);
    return i == D_JPY ? q : q * MULT[i] * px;
}

double drv_step(int i) { return is_fut(i) ? 1 : 1000; }

/* FX pairs are quoted base/quote: EUR/USD's base is the euro, USD/JPY's is the dollar */
float drv_us_rate(int i, int base) {
    int us_base = i == D_JPY;
    return base == us_base ? G.m.rate : G.d[i].carry;
}

double drv_margin(void) {
    double m = 0;
    for (int i = 0; i < NUM_DRV; i++) if (G.d[i].qty) m += IM[i] * drv_notional(i, G.d[i].qty, drv_price(i));
    return m;
}

double drv_unreal(void) {
    double u = 0;
    for (int i = 0; i < NUM_DRV; i++) if (G.d[i].qty) u += drv_pnl(i, G.d[i].qty, G.d[i].mark, drv_price(i));
    return u;
}

static void reset_hist(Drv *d, float p) {
    d->base = p;
    for (int k = 0; k < DRV_HIST; k++) d->h[k] = 0;
}

void drv_init(void) {
    static const float SPOT0[NUM_DRV] = { 1000, 75, 1950, 1.08f, 1.27f, 150, 0.66f };
    for (int i = 0; i < NUM_DRV; i++) {
        Drv *d = &G.d[i];
        memset(d, 0, sizeof *d);
        d->spot = i == D_PX ? px_spot() : SPOT0[i] * expf(rnd_gauss() * 0.05f);
        d->fair = d->spot;
        d->carry = i == D_PX ? 0.015f : i == D_OIL ? 0.03f : i == D_GOLD ? 0.005f : FXRATE0[i] + 0.6f * (G.m.rate - 0.03f);
        if (!is_fut(i)) d->diff = d->carry - G.m.rate;
        float p = drv_price(i);
        d->prev = d->open = d->hi = d->lo = p;
        reset_hist(d, p);
        /* a made-up past, walking back from today (PX uses the index's own) */
        static const float VOL[NUM_DRV] = { 0, 0.35f, 0.15f, 0.07f, 0.08f, 0.09f, 0.10f };
        float x = 0;
        for (int k = DRV_HIST - 1; k >= 0; k--) {
            if (i == D_PX) {
                int j = (G.hist_pos - (DRV_HIST - k) + HIST * 2) % HIST;
                float v = G.hist_n >= DRV_HIST - k ? G.idx_hist[j] : 0;
                x = v > 0 ? logf(v / p) : x;
            }
            d->h[k] = (int16_t)clampf(x * 4096.0f, -32000, 32000);
            if (i != D_PX) x -= VOL[i] / sqrtf(DAYS_PER_YEAR) * rnd_gauss();
        }
    }
    G.d_hist_n = DRV_HIST; G.d_hist_pos = 0;
}

/* a currency's value in dollars, whichever way round its pair is quoted */
static float fx_value(int i) { return i == D_JPY ? 1.0f / G.d[i].spot : G.d[i].spot; }
static void fx_set(int i, float v) { G.d[i].spot = i == D_JPY ? 1.0f / v : v; }

void drv_tick(void) {
    if (!(G.d[D_OIL].spot > 0)) drv_init();
    Macro *m = &G.m;
    float sq = sqrtf(DT);
    /* oil: mean-reverting, with shocks from drv_day */
    Drv *o = &G.d[D_OIL];
    float lo = logf(o->spot);
    float r = 1.5f * (logf(o->fair) - lo) * DT + 0.35f * sqrtf(m->hm) * sq * rnd_gauss();
    o->spot *= expf(r);
    drv_oil_ret = r;
    /* gold: cheaper when real yields are high, dearer when markets are scared */
    Drv *g = &G.d[D_GOLD];
    float target = g->fair * expf(-6.0f * (m->y10 - m->infl - 0.015f) - 0.25f * m->sentiment);
    g->spot *= expf(1.0f * (logf(target) - logf(g->spot)) * DT + 0.15f * sq * rnd_gauss() + 0.1f * drv_oil_ret);
    /* currencies */
    for (int i = NUM_FUT; i < NUM_DRV; i++) {
        Drv *d = &G.d[i];
        float diff = d->carry - m->rate;
        float x = logf(fx_value(i));
        float fv = i == D_JPY ? 1.0f / d->fair : d->fair;
        x += 1.0f * (logf(fv) - x) * DT + FXVOL[i] * sq * rnd_gauss() + 3.0f * (diff - d->diff);
        /* risk-off: the yen gains, the Aussie dollar loses */
        if (i == D_JPY) x -= 0.02f * (m->sentiment - 0) * DT * 50;
        if (i == D_AUD) x += 0.015f * drv_oil_ret;
        d->diff = diff;
        fx_set(i, expf(x));
    }
    for (int i = 0; i < NUM_DRV; i++) {
        Drv *d = &G.d[i];
        float p = drv_price(i);
        if (G.hour == 0) d->open = d->hi = d->lo = p;
        if (p > d->hi) d->hi = p;
        if (p < d->lo) d->lo = p;
    }
}

static void log_drv(int i, int side, double q, float px, float pnl) {
    log_player(i, side, 8, (float)q, px, pnl);   /* kind 8: futures & FX, asset = contract */
}

static double drv_fee(int i, double q, float px) {
    if (G.freetrade || CFG.fees == FEE_NONE) return 0;
    if (CFG.fees == FEE_FLAT) return 5.0;
    if (is_fut(i)) return 2.5 * fabs(q);
    double f = drv_notional(i, q, px) * 0.00002;
    return f < 1 ? 1 : f;
}

int drv_trade(int i, double q, char *msg, int msglen) {
    Drv *d = &G.d[i];
    Account *me = &G.acc[0];
    if (q == 0) return 0;
    double old = d->qty, nw = old + q;
    if (fabs(nw) < 1e-9) nw = 0;
    float px = drv_fill_price(i, q > 0);
    int adding = fabs(nw) > fabs(old) + 1e-9;
    if (adding && scn_forbids(R_FUT)) { snprintf(msg, msglen, "%s", scn_forbids(R_FUT)); return 0; }
    if (adding && !G.nomargin) {
        double need = IM[i] * (drv_notional(i, nw, px) - drv_notional(i, old, px));
        double free = free_cash(0);
        if (need > free) {
            char a[24], b[24]; fmt_money(a, need); fmt_money(b, free > 0 ? free : 0);
            snprintf(msg, msglen, "Needs %s margin, %s free", a, b);
            return 0;
        }
    }
    /* settle the open position to this price, then trade */
    if (old) { double v = drv_pnl(i, old, d->mark, px); me->cash += v; d->paid += (float)v; }
    float pnl = 0;
    if (old && (old > 0) != (q > 0)) {
        double closing = fmin(fabs(q), fabs(old));
        pnl = (float)drv_pnl(i, closing * (old > 0 ? 1 : -1), d->avg, px);
        me->realized += pnl;
    }
    if (old == 0 || (old > 0) == (q > 0)) d->avg = (float)((fabs(old) * d->avg + fabs(q) * px) / fabs(nw));
    else if (fabs(q) > fabs(old)) d->avg = px;
    double fee = drv_fee(i, q, px);
    me->cash -= fee; me->fees += fee; me->trades++;
    d->qty = nw; d->mark = px;
    if (nw == 0) { d->avg = 0; d->paid = 0; } else d->paid -= (float)fee;
    if (pnl) tax_gain(MAX_ASSETS + i, NO_ASSET, pnl);
    review_fill(MAX_ASSETS + i, DRV_TK[i], old, nw, pnl, drv_notional(i, fmax(fabs(old), fabs(nw)), px));
    log_drv(i, q > 0 ? (old < 0 ? SIDE_COVER : SIDE_BUY) : (old > 0 ? SIDE_SELL : SIDE_SHORT), fabs(q), px, pnl);
    char ps[16]; fmt_price(ps, px);
    snprintf(msg, msglen, "%s %g %s @ %s%s", q > 0 ? "Bought" : "Sold", fabs(q), DRV_TK[i], ps,
             is_fut(i) ? (fabs(q) == 1 ? " (1 contract)" : " (contracts)") : "");
    return 1;
}

void drv_margin_check(void) {
    if (G.nomargin) return;
    for (int guard = 0; guard < NUM_DRV; guard++) {
        double held = drv_margin();
        if (held <= 0 || equity_of(0) >= 0.75 * held) return;
        int worst = -1; double wv = 0;
        for (int i = 0; i < NUM_DRV; i++) {
            double v = G.d[i].qty ? IM[i] * drv_notional(i, G.d[i].qty, drv_price(i)) : 0;
            if (v > wv) { wv = v; worst = i; }
        }
        if (worst < 0) return;
        char m[48];
        drv_trade(worst, -G.d[worst].qty, m, sizeof m);
        snprintf(EV.msg, sizeof EV.msg, "MARGIN CALL: closed your %s position", DRV_TK[worst]);
        EV.flags |= EV_PAUSE;
        add_news(NO_ASSET, -1, "Margin call: your %s position was closed", DRV_TK[worst]);
    }
}

/* ---------- the close ---------- */
static void oil_shock(void) {
    Drv *o = &G.d[D_OIL];
    int up = rnd_f() < 0.5f;
    float sz = rnd_range(0.06f, 0.18f);
    static const char *UP[] = { "Oil producers agree deep output cuts", "Pipeline outage cuts crude supply",
                                "Shipping lanes threatened: crude spikes" };
    static const char *DN[] = { "Oil producers open the taps", "Crude glut: storage tanks fill up",
                                "Demand fears sink crude" };
    o->spot *= up ? 1 + sz : 1 - sz;
    o->fair *= up ? 1 + sz * 0.4f : 1 - sz * 0.4f;
    o->carry = clampf(o->carry + (up ? 0.08f : -0.06f), -0.10f, 0.25f);
    drv_oil_ret += logf(up ? 1 + sz : 1 - sz);
    add_news(NO_ASSET, up ? 0 : 0, "%s (oil %+.0f%%)", (up ? UP : DN)[rnd_int(3)], (up ? sz : -sz) * 100);
    /* energy companies earn more when crude is dear */
    for (int i = 0; i < G.nstocks; i++)
        if (G.a[i].sector == SEC_ENERGY && !G.a[i].delisted) news_gap(i, (up ? 1 : -1) * sz * 0.35f, 1);
}

static void fx_bank(int i) {
    static const char *BANK[NUM_DRV] = { 0, 0, 0, "The euro central bank", "The Bank of England", "The Bank of Japan", "Australia's central bank" };
    Drv *d = &G.d[i];
    float target = FXRATE0[i] + 0.6f * (G.m.rate - 0.03f) + 0.004f * rnd_gauss();
    if (target < -0.005f) target = -0.005f;
    float gap = target - d->carry;
    if (fabsf(gap) < 0.0015f) return;
    float step = gap > 0 ? 0.0025f : -0.0025f;
    if (fabsf(gap) > 0.008f && rnd_f() < 0.3f) step *= 2;
    d->carry += step;
    add_news(NO_ASSET, 0, "%s %s rates %.2f%% to %.2f%%", BANK[i], step > 0 ? "raises" : "cuts", fabsf(step) * 100, d->carry * 100);
}

void drv_day(void) {
    Account *me = &G.acc[0];
    Macro *m = &G.m;
    /* settle, and pay or charge the day's carry on currencies */
    for (int i = 0; i < NUM_DRV; i++) {
        Drv *d = &G.d[i];
        float p = drv_price(i);
        if (d->qty) {
            double v = drv_pnl(i, d->qty, d->mark, p);
            me->cash += v; d->paid += (float)v; d->mark = p;
            if (!is_fut(i)) {
                double c = (d->qty > 0 ? 1 : -1) * drv_notional(i, d->qty, p) *
                           (drv_us_rate(i, 1) - drv_us_rate(i, 0)) / DAYS_PER_YEAR;
                me->cash += c; d->paid += (float)c;
            }
        }
        d->prev = p;
        d->h[G.d_hist_pos] = (int16_t)clampf(logf(p / d->base) * 4096.0f, -32000, 32000);
    }
    G.d_hist_pos = (G.d_hist_pos + 1) % DRV_HIST;
    if (G.d_hist_n < DRV_HIST) G.d_hist_n++;
    /* the slow drifts */
    G.d[D_OIL].fair *= expf((m->infl + 1.5f * (m->gdp - 0.02f)) / DAYS_PER_YEAR);
    G.d[D_GOLD].fair *= expf(m->infl / DAYS_PER_YEAR);
    G.d[D_OIL].carry += (0.03f - G.d[D_OIL].carry) * 0.03f;
    if (CFG.f_news && rnd_f() < 0.015f) oil_shock();
    for (int i = NUM_FUT; i < NUM_DRV; i++) if (rnd_f() < 0.025f) fx_bank(i);
    /* expiry: futures settle at spot, then the next month takes over at its own
     * (carried) price; a rolled position pays that basis, as it would for real */
    if (drv_days_left() == 1) {
        for (int i = 0; i < NUM_FUT; i++) {
            Drv *d = &G.d[i];
            float s = i == D_PX ? px_spot() : d->spot;
            float nx = s * expf((G.m.rate - d->carry) * (float)FUT_CYCLE / DAYS_PER_YEAR);
            d->prev = nx;
            if (!d->qty) continue;
            double v = drv_pnl(i, d->qty, d->mark, s);
            me->cash += v; d->paid += (float)v;
            if (CFG.fut_roll) {
                d->mark = nx; d->avg += nx - s;
                snprintf(EV.msg, sizeof EV.msg, "%s futures expired at %.2f: rolled to next month", DRV_TK[i], s);
            } else {
                float pnl = (float)drv_pnl(i, d->qty, d->avg, s);
                me->realized += pnl;
                tax_gain(MAX_ASSETS + i, NO_ASSET, pnl);
                review_fill(MAX_ASSETS + i, DRV_TK[i], d->qty, 0, pnl, drv_notional(i, d->qty, s));
                log_drv(i, d->qty > 0 ? SIDE_SELL : SIDE_COVER, fabs(d->qty), s, pnl);
                snprintf(EV.msg, sizeof EV.msg, "%s futures expired at %.2f: position settled", DRV_TK[i], s);
                d->qty = 0; d->avg = 0; d->paid = 0; d->mark = 0;
            }
        }
    }
}
