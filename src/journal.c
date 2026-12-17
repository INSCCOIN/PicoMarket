/* Trade journal: CSV files in the save folder, for a spreadsheet.
 *   journal_trades.csv  every fill: stocks, crypto, funds, options, futures
 *   journal_events.csv  dividends, splits, fees, taxes, fines, bank moves,
 *                       loans, credit changes, bank failures, scenario results
 *   journal_daily.csv   one row per trading day: net worth and its parts
 * Dates are ISO (2001-03-14: year 1 of a game is 2001) so spreadsheets read
 * them as dates; text is quoted; numbers have no thousands separators.
 * Rows wait in RAM and are appended as often as the settings say. Nothing
 * is recorded while the journal is switched off. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "game.h"
#include "settings.h"
#include "platform.h"

#define TRADES_FILE "journal_trades.csv"
#define EVENTS_FILE "journal_events.csv"
#define DAILY_FILE  "journal_daily.csv"

static const char TRADES_HEAD[] =
    "game,date,day,time,type,ticker,name,sector,side,qty,price,value,fee,"
    "position_after,avg_cost,realized_pnl,pnl_pct,cash_after,equity_after\n";
static const char EVENTS_HEAD[] = "game,date,day,time,event,ticker,detail,amount,cash_after\n";
static const char DAILY_HEAD[] =
    "game,date,day,equity,cash,long_value,short_value,bank_deposits,bank_debt,futures_margin,"
    "day_pl,day_pct,total_return_pct,px_level,px_day_pct,vs_px_pct,trades,fees,interest_in,interest_out\n";

static char tbuf[4096];   static int tlen;   /* flushed when full */
static char ebuf[2048];   static int elen;
static char wbuf[2048];   static int wlen;
static int lost;          /* rows dropped because the folder could not be written */
static int day_trades;    /* fills since the last daily row */
static double day_fees;

static const char *SIDES[] = { "buy", "sell", "short", "cover" };

/* the game calendar as an ISO date: 12 months of 21 trading days */
static void date_of(char *b, int day) {
    int y = (day >= 0 ? day / DAYS_PER_YEAR : -((-day + DAYS_PER_YEAR - 1) / DAYS_PER_YEAR)) + 1;
    int t = day - (y - 1) * DAYS_PER_YEAR;
    sprintf(b, "%04d-%02d-%02d", 2000 + y, t / 21 + 1, (t % 21) * 30 / 21 + 1);
}

/* a number with up to dp decimals, trailing zeros dropped, never 1e+06 */
static char *num(char *b, double v, int dp) {
    if (!isfinite(v)) { b[0] = 0; return b; }
    sprintf(b, "%.*f", dp, v);
    char *d = strchr(b, '.');
    if (d) {
        char *e = b + strlen(b) - 1;
        while (e > d && *e == '0') *e-- = 0;
        if (e == d) *e = 0;
    }
    if (!strcmp(b, "-0")) strcpy(b, "0");
    return b;
}
static char *money(char *b, double v) { sprintf(b, "%.2f", isfinite(v) ? v : 0); return b; }
static char *price(char *b, double v) { double a = fabs(v); return num(b, v, a >= 100 ? 2 : a >= 1 ? 4 : 8); }

/* text in quotes, inner quotes doubled */
static char *quote(char *b, int sz, const char *s) {
    int n = 0;
    b[n++] = '"';
    for (; s && *s && n < sz - 3; s++) { if (*s == '"') b[n++] = '"'; b[n++] = *s; }
    b[n++] = '"'; b[n] = 0;
    return b;
}

static void append(char *buf, int *len, int cap, const char *row) {
    int n = (int)strlen(row);
    if (*len + n >= cap) journal_flush();
    if (*len + n >= cap) { lost++; return; }       /* nowhere to write: keep what fits */
    memcpy(buf + *len, row, n);
    *len += n;
}

static int row_start(char *r, int sz, int with_time) {
    char d[20]; date_of(d, G.day);
    if (with_time) return snprintf(r, sz, "%08lX,%s,%ld,%02d:00,", (unsigned long)G.seed, d, (long)G.day + 1, 10 + G.hour);
    return snprintf(r, sz, "%08lX,%s,%ld,", (unsigned long)G.seed, d, (long)G.day + 1);
}

static void trade_row(const char *type, const char *tk, const char *name, const char *sector, const char *side,
                      double qty, double px, double value, double fee, int have_pos, double pos, double avg, double pnl) {
    char r[400], q1[40], q2[64], q3[40], a[24], b[24], c[24], d[24], e[24], f[24], g[24], h[24], k[24], m[24];
    int n = row_start(r, sizeof r, 1);
    if (qty < 0) qty = -qty;
    if (value < 0) value = -value;
    /* return on what the closed part cost: sells gain pnl over cost, covers the other way */
    double basis = !strcmp(side, "cover") ? value + pnl : value - pnl;
    int closing = pnl != 0 && basis > 0;
    snprintf(r + n, sizeof r - n, "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n",
             type, quote(q1, sizeof q1, tk), quote(q2, sizeof q2, name), quote(q3, sizeof q3, sector), side,
             num(a, qty, 6), price(b, px), money(c, value), money(d, fee),
             have_pos ? num(e, pos, 6) : "", have_pos && pos != 0 ? price(f, avg) : "",
             money(g, pnl), closing ? num(h, pnl / basis * 100, 2) : "",
             money(k, G.acc[0].cash), money(m, equity_of(OWNER_PLAYER)));
    append(tbuf, &tlen, sizeof tbuf, r);
    day_trades++; day_fees += fee;
}

static void event_row(const char *what, const char *tk, const char *detail, double amount) {
    if (!CFG.csv_on || !CFG.csv_events) return;
    char r[300], q1[40], q2[120], a[24], c[24];
    int n = row_start(r, sizeof r, 1);
    snprintf(r + n, sizeof r - n, "%s,%s,%s,%s,%s\n", what, quote(q1, sizeof q1, tk), quote(q2, sizeof q2, detail),
             money(a, amount), money(c, G.acc[0].cash));
    append(ebuf, &elen, sizeof ebuf, r);
}

/* called from log_player for every entry in the in-game log */
void journal_trade(int ai, int side, int kind, float qty, float px, float fee, float pnl) {
    if (!CFG.csv_on) return;
    const char *tk = ai < G.nassets ? G.a[ai].tk : "";
    switch (kind) {
    case 0: case 3: case 4: {       /* fills, margin-call sales, delisting payouts */
        if (!CFG.csv_trades) return;
        const Asset *a = ai < G.nassets ? &G.a[ai] : 0;
        const char *sec = !a ? "" : a->crypto ? "Crypto" : a->bond ? "Bond" : a->etf ? "Index fund" : sector_name(a->sector);
        trade_row(kind == 3 ? "margin call" : kind == 4 ? "delisted" : "trade", tk, a ? a->name : "", sec, SIDES[side & 3],
                  qty, px, (double)qty * px, fee, 1, ai < G.nassets ? G.ppos[ai] : 0, ai < G.nassets ? G.pavg[ai] : 0, pnl);
        return;
    }
    case 8: {                       /* futures and FX: asset is the contract */
        if (!CFG.csv_trades) return;
        const char *c = ai < NUM_DRV ? DRV_TK[ai] : "";
        char nm[32]; snprintf(nm, sizeof nm, "%s future", c);
        trade_row("future", c, nm, "Futures", SIDES[side & 3], qty, px, (double)qty * px, fee, 0, 0, 0, pnl);
        return;
    }
    case 1: { char d[64]; snprintf(d, sizeof d, "%g shares %s, %.4g a share", fabs(qty), qty < 0 ? "short (you pay)" : "held", px);
              event_row("dividend", tk, d, (double)qty * px); return; }
    case 2:  event_row("fee", tk, "broker fee", -fabs(px)); return;
    case 9:  event_row("fine", tk, "insider trading fine", -fabs(px)); return;
    case 10: event_row("tax", tk, "tax on gains", -fabs(px)); return;
    default: return;                /* options: journal_option writes those */
    }
}

void journal_option(const char *what, int ai, int call, float strike, int expiry, float qty, float px, float fee, float pnl) {
    if (!CFG.csv_on || !CFG.csv_options) return;
    char tk[40], nm[64], d[20];
    date_of(d, expiry);
    snprintf(tk, sizeof tk, "%s %g%s", G.a[ai].tk, strike, call ? "C" : "P");
    snprintf(nm, sizeof nm, "%s %s %.2f exp %s", G.a[ai].tk, call ? "call" : "put", strike, d);
    trade_row("option", tk, nm, "Options", what, qty, px, (double)qty * px * OPT_MULT, fee, 0, 0, 0, pnl);
}

void journal_event(int ai, const char *what, float amount) {
    char d[40]; snprintf(d, sizeof d, "factor %g", amount);
    event_row(what, ai < G.nassets ? G.a[ai].tk : "", d, 0);
}

void journal_note(const char *what, const char *detail, double amount) { event_row(what, "", detail, amount); }

void journal_day(void) {
    if (!CFG.csv_on) return;
    static double prev_px = -1, prev_in = -1, prev_out = -1;
    static uint32_t prev_seed;
    if (prev_seed != G.seed) { prev_px = prev_in = prev_out = -1; prev_seed = G.seed; }
    double px = G.idx_base > 0 ? 1000 * index_value(0) / G.idx_base : 0;
    double din = prev_in >= 0 ? G.bank_int_in - prev_in : 0, dout = prev_out >= 0 ? G.bank_int_out - prev_out : 0;
    if (CFG.csv_networth) {
        char r[400], s[16][24];
        double eq = equity_of(OWNER_PLAYER), prev = G.acc[0].eq_prev > 0 ? G.acc[0].eq_prev : G.start_cash;
        double dpct = prev > 0 ? (eq / prev - 1) * 100 : 0;
        double pxd = prev_px > 0 ? (px / prev_px - 1) * 100 : 0;
        int n = row_start(r, sizeof r, 0);
        snprintf(r + n, sizeof r - n, "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%d,%s,%s,%s\n",
                 money(s[0], eq), money(s[1], G.acc[0].cash), money(s[2], long_value(OWNER_PLAYER)),
                 money(s[3], short_value(OWNER_PLAYER)), money(s[4], bank_deposits()), money(s[5], bank_debt()),
                 money(s[6], drv_margin()), money(s[7], eq - prev), num(s[8], dpct, 2),
                 num(s[9], (eq / G.start_cash - 1) * 100, 2), num(s[10], px, 2),
                 prev_px > 0 ? num(s[11], pxd, 2) : "", prev_px > 0 ? num(s[12], dpct - pxd, 2) : "",
                 day_trades, money(s[13], day_fees), money(s[14], din), money(s[15], dout));
        append(wbuf, &wlen, sizeof wbuf, r);
    }
    prev_px = px; prev_in = G.bank_int_in; prev_out = G.bank_int_out;
    day_trades = 0; day_fees = 0;
    int d = G.day + 1;
    if (CFG.csv_every == CSV_DAY || (CFG.csv_every == CSV_WEEK && d % 5 == 0) ||
        (CFG.csv_every == CSV_MONTH && d % 21 == 0)) journal_flush();
}

static int write_file(const char *name, const char *head, char *buf, int *len) {
    if (!*len) return 1;
    void *f = plat_fopen(name, 0);
    int fresh = !f;
    if (f) plat_fclose(f);
    f = plat_fopen(name, 2);
    if (!f) return 0;
    int ok = 1;
    if (fresh) ok = plat_fwrite(f, head, (int)strlen(head)) == (int)strlen(head);
    ok = plat_fwrite(f, buf, *len) == *len && ok;
    ok = plat_fclose(f) && ok;
    if (ok) *len = 0;
    return ok;
}

void journal_flush(void) {
    if (!tlen && !elen && !wlen) return;
    if (!plat_fs_ready()) return;
    write_file(TRADES_FILE, TRADES_HEAD, tbuf, &tlen);
    write_file(EVENTS_FILE, EVENTS_HEAD, ebuf, &elen);
    write_file(DAILY_FILE, DAILY_HEAD, wbuf, &wlen);
}
