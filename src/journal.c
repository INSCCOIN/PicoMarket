/* Trade journal: CSV files on the SD card for reading on a PC.
 *   PicoMarket/trades.csv    trades, options and events, one row each
 *   PicoMarket/networth.csv  one row per trading day
 * Rows wait in RAM and are appended to the files as often as the settings
 * say (every day, week, month or only when the game is saved). Nothing is
 * recorded while the journal is switched off. */
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "settings.h"
#include "platform.h"

#define TRADES_FILE "trades.csv"
#define WORTH_FILE  "networth.csv"

static char tbuf[2048];   static int tlen;   /* flushed to the card when full */
static char wbuf[2048];   static int wlen;
static int lost;          /* rows dropped because the card was missing */

static const char *SIDES[] = { "buy", "sell", "short", "cover" };

static void date_of(char *b, int day) {
    int y = (day >= 0 ? day / DAYS_PER_YEAR : -((-day + DAYS_PER_YEAR - 1) / DAYS_PER_YEAR)) + 1;
    int t = day - (y - 1) * DAYS_PER_YEAR;
    sprintf(b, "Y%d-M%02d-D%02d", y, t / 21 + 1, (t % 21) * 30 / 21 + 1);
}

static void append(char *buf, int *len, int cap, const char *row) {
    int n = (int)strlen(row);
    if (*len + n >= cap) journal_flush();
    if (*len + n >= cap) { lost++; return; }       /* no card: keep what fits */
    memcpy(buf + *len, row, n);
    *len += n;
}

static void row_start(char *r, int sz, const char *type) {
    char d[20]; date_of(d, G.day);
    snprintf(r, sz, "%08lX,%ld,%s,%02d:00,%s,", (unsigned long)G.seed, (long)G.day + 1, d, 10 + G.hour, type);
}

void journal_trade(int ai, int side, int kind, float qty, float price, float fee, float pnl) {
    if (!CFG.csv_on) return;
    static const char *KIND[] = { "trade", "dividend", "fee", "margin call", "delisted" };
    int is_event = kind == 1 || kind == 2 || kind == 4;
    if (is_event ? !CFG.csv_events : !CFG.csv_trades) return;
    char r[200]; row_start(r, sizeof r, KIND[kind < 5 ? kind : 0]);
    const char *tk = ai < G.nassets ? G.a[ai].tk : "";
    int n = (int)strlen(r);
    double val = (double)qty * price;
    if (val < 0) val = -val;
    snprintf(r + n, sizeof r - n, "%s,%s,%.6g,%.6g,%.2f,%.2f,%.2f,%.2f\n",
             tk, SIDES[side & 3], qty < 0 ? -qty : qty, price, val, fee, pnl, G.acc[0].cash);
    append(tbuf, &tlen, sizeof tbuf, r);
}

void journal_option(const char *what, int ai, int call, float strike, int expiry, float qty, float price, float fee, float pnl) {
    if (!CFG.csv_on || !CFG.csv_options) return;
    char r[200]; row_start(r, sizeof r, "option");
    int n = (int)strlen(r);
    snprintf(r + n, sizeof r - n, "%s %.2f %s day %d,%s,%.0f,%.4f,%.2f,%.2f,%.2f,%.2f\n",
             G.a[ai].tk, strike, call ? "call" : "put", expiry + 1, what, qty, price,
             (double)qty * price * OPT_MULT, fee, pnl, G.acc[0].cash);
    append(tbuf, &tlen, sizeof tbuf, r);
}

void journal_event(int ai, const char *what, float amount) {
    if (!CFG.csv_on || !CFG.csv_events) return;
    char r[200]; row_start(r, sizeof r, what);
    int n = (int)strlen(r);
    snprintf(r + n, sizeof r - n, "%s,,%.6g,,,,,%.2f\n", ai < G.nassets ? G.a[ai].tk : "", amount, G.acc[0].cash);
    append(tbuf, &tlen, sizeof tbuf, r);
}

void journal_day(void) {
    if (!CFG.csv_on) return;
    if (CFG.csv_networth) {
        char r[160], d[20]; date_of(d, G.day);
        double eq = equity_of(0), prev = G.acc[0].eq_prev > 0 ? G.acc[0].eq_prev : G.start_cash;
        snprintf(r, sizeof r, "%08lX,%ld,%s,%.2f,%.2f,%.2f,%.2f\n", (unsigned long)G.seed, (long)G.day + 1, d,
                 eq, G.acc[0].cash, eq - prev, (eq / G.start_cash - 1) * 100);
        append(wbuf, &wlen, sizeof wbuf, r);
    }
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
    if (!tlen && !wlen) return;
    if (!plat_fs_ready()) return;
    write_file(TRADES_FILE, "game,day,date,time,type,ticker,side,qty,price,value,fee,pnl,cash_after\n", tbuf, &tlen);
    write_file(WORTH_FILE, "game,day,date,equity,cash,day_pl,total_return_pct\n", wbuf, &wlen);
}
