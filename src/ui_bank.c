/* Bank screen: deposits, the credit line and the rate sheet. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "ui.h"

static void prefill(const char *s) {
    U.cmd_on = 1; snprintf(U.cmd, sizeof U.cmd, "%s", s); U.cmd_len = (int)strlen(U.cmd);
}
/* 3m, 18m, 5y, 30y */
static const char *term_txt(int days) {
    static char t[16];
    int m = days / DAYS_PER_MONTH;
    if (m >= 12 && m % 12 == 0) snprintf(t, sizeof t, "%dy", m / 12); else snprintf(t, sizeof t, "%dm", m);
    return t;
}
/* days left as days, months or years */
static const char *left_txt(int d) {
    static char t[16];
    if (d < 0) d = 0;
    if (d < 100) snprintf(t, sizeof t, "%dd", d);
    else if (d < DAYS_PER_YEAR * 2) snprintf(t, sizeof t, "%dmo", d / DAYS_PER_MONTH);
    else snprintf(t, sizeof t, "%dy", d / DAYS_PER_YEAR);
    return t;
}

static void short_money(char *o, double v) {
    if (v >= 1e6) { o[0] = '$'; fmt_short(o + 1, v, 2); }
    else if (v >= 1e4) sprintf(o, "$%.1fK", v / 1e3);
    else sprintf(o, "$%.0f", v);
}

static void scr_bank_wide(void);
void scr_bank(void) {
    if (WIDE && R_END >= 34) { scr_bank_wide(); return; }
    char a[24], b[24];
    if (U.ksel < 0 || U.ksel >= NBANKS) U.ksel = 0;
    int k = U.ksel;
    double eq = equity_of(OWNER_PLAYER), debt = bank_debt();
    const int R = 17;   /* the right pane starts here */
    int d = (R_END - 24) / 2;   /* extra rows on a big screen: half to the chart, half to the loans */

    /* ---- left: the banks, a row each ---- */
    for (int i = 0; i < NBANKS; i++) {
        int r = 2 + i, on = i == k;
        int lend = bank_lending(i), st = bank_stress(i) > 0.004f;
        int sc = !lend ? C_DN : st ? C_ORANGE : C_UP;
        if (on) { gfx_fill(0, ROWY(r), (R - 1) * CW, CH, C_PANEL); gfx_fill(0, ROWY(r), 2, CH, C_HI); }
        gfx_fill(CW + 1, ROWY(r) + 4, 4, 4, sc);
        gfx_textf(2, r, on ? C_HI : C_FG, -1, "%d %.10s", i + 1, bank_name(i));
        if (bank_debt_at(i) > 0) gfx_char_px((R - 2) * CW, ROWY(r), '-', C_ORANGE, -1);
        else if (G.bk_dep[i] > 0) gfx_char_px((R - 2) * CW, ROWY(r), '+', C_UP, -1);
    }
    gfx_text(1, 11, "</>", C_HI, -1); gfx_text(5, 11, "pick a bank", C_DIM, -1);

    /* ---- left, below: your credit ---- */
    int g = credit_grade();
    int gc = g >= CR_B ? C_DN : g >= CR_BB ? C_ORANGE : C_UP;
    gfx_text(1, 13, "CREDIT", C_DIM, -1);
    const char *gn = credit_name(g);
    for (int i = 0; gn[i]; i++) gfx_char_scaled(CW + i * CW * 3, ROWY(14), gn[i], 3, gc);
    double lim = credit_limit();
    short_money(a, debt); short_money(b, lim);
    gfx_text(1, 18, "used", C_DIM, -1); gfx_text(6, 18, a, C_FG, -1);
    gfx_text(1, 20, "of", C_DIM, -1); gfx_text(6, 20, b, C_DIM, -1);
    {
        double f = lim > 0 ? debt / lim : debt > 0; if (f > 1) f = 1;
        int x = CW, y = ROWY(19) + 3, w = (R - 3) * CW;
        gfx_fill(x, y, w, 5, C_DARK);
        if (f > 0) gfx_fill(x, y, (int)(w * f) < 2 ? 2 : (int)(w * f), 5, f > 0.8 ? C_DN : C_ORANGE);
    }
    short_money(a, borrow_room());
    gfx_text(1, 21, "room", C_DIM, -1); gfx_text(6, 21, a, C_UP, -1);
    if (debt > 0) {
        short_money(a, debt / 3);
        gfx_text(1, 22, "call <", C_DIM, -1); gfx_text(8, 22, a, eq < debt / 2 ? C_DN : C_FG, -1);
    }
    if (G.loan_calls) gfx_textf(1, 23, C_DN, -1, "%d call%s", G.loan_calls, G.loan_calls == 1 ? "" : "s");
    if (G.bank_free) gfx_text(8, 13, "free", C_MAG, -1);
    gfx_fill((R - 1) * CW + 2, ROWY(2), 1, ROWY(R_END) - ROWY(2), C_DARK);   /* the divider */

    /* ---- right: the selected bank's statement ---- */
    gfx_textf(R, 2, C_HI, -1, "%.24s", bank_name(k));
    if (G.bk_dep_fix[k] > 0 || G.bk_loan_fix[k] > 0) gfx_text(COLS - 6, 2, "fixed", C_MAG, -1);
    if (G.bk_ai[k] < G.nassets) {
        const Asset *t = &G.a[G.bk_ai[k]];
        float h = bank_health(k);
        fmt_price(a, t->price);
        gfx_textf(R, 3, C_DIM, -1, "%s %s %s", G.bk_kind[k] == BK_STOCK ? "listed as" : "follows", t->tk, a);
        gfx_textf(COLS - 12, 3, pct_color(h), -1, "60d %+6.1f%%", h * 100);
        draw_chart(R * CW, ROWY(4), (COLS - R) * CW - 2, (4 + d) * CH, G.bk_ai[k], WIDE ? 365 : 60, 0);
    } else gfx_text(R, 3, "a private, unlisted bank", C_DIM, -1);

    /* the account */
    gfx_fill(R * CW, ROWY(9 + d), (COLS - R) * CW, CH, C_PANEL);
    gfx_text(R + 1, 9 + d, "SAVED HERE", C_DIM, C_PANEL);
    gfx_text(R + 19, 9 + d, "OWED HERE", C_DIM, C_PANEL);
    fmt_money(a, G.bk_dep[k]); fmt_money(b, bank_debt_at(k));
    gfx_text(R + 1, 10 + d, a, G.bk_dep[k] > 0 ? C_UP : C_DARK, -1);
    gfx_text(R + 19, 10 + d, b, bank_debt_at(k) > 0 ? C_ORANGE : C_DARK, -1);
    fmt_money(a, G.bk_earned[k]);
    gfx_textf(R + 1, 11 + d, C_DIM, -1, "+%s earned", a);
    short_money(a, G.bk_line[k]);
    if (G.bk_line[k] > 0) gfx_textf(R + 19, 11 + d, C_DIM, -1, "line %s", a);

    /* its rates */
    gfx_fill(R * CW, ROWY(13 + d), (COLS - R) * CW, CH, C_PANEL);
    gfx_text(R + 1, 13 + d, "RATES", C_DIM, C_PANEL);
    gfx_text(R + 1, 14 + d, "Savings", C_DIM, -1);     gfx_textf(R + 10, 14 + d, C_UP, -1, "%5.2f%%", bank_dep_rate(k) * 100);
    gfx_text(R + 19, 14 + d, "Line", C_DIM, -1);       gfx_textf(R + 28, 14 + d, C_ORANGE, -1, "%5.2f%%", bank_line_rate(k) * 100);
    static const int T[4] = { 12, 60, 120, 360 };
    for (int i = 0; i < 4; i++) {
        int c = R + 1 + (i & 1) * 18, r = 15 + d + i / 2;
        gfx_textf(c, r, C_DIM, -1, "%dy fixed", T[i] / 12);
        gfx_textf(c + 9, r, C_FG, -1, "%5.2f%%", bank_term_rate(k, T[i]) * 100);
    }

    /* term loans, every bank */
    gfx_fill(R * CW, ROWY(18 + d), (COLS - R) * CW, CH, C_PANEL);
    gfx_text(R + 1, 18 + d, "TERM LOANS", C_DIM, C_PANEL);
    int row = 19 + d, any = 0;
    for (int j = 0; j < MAX_TLOANS; j++) {
        if (G.tl_amt[j] <= 0) continue;
        any = 1;
        short_money(a, G.tl_amt[j]);
        int here = G.tl_bank[j] == k;
        gfx_textf(R + 1, row, here ? C_FG : C_DIM, -1, "@%d %-5s", G.tl_bank[j] + 1, term_txt(G.tl_days[j]));
        gfx_textf(R + 11, row, C_ORANGE, -1, "%7s", a);
        gfx_textf(R + 19, row, C_DIM, -1, "%.2f%%", G.tl_rate[j] * 100);
        if (G.tl_pay[j] == TP_END) gfx_textf(R + 26, row, C_DIM, -1, "end %s", left_txt(tloan_next_due(j)));
        else { short_money(b, tloan_payment(j)); gfx_textf(R + 26, row, C_DIM, -1, "%s %s", b, left_txt(tloan_next_due(j))); }
        row++;
    }
    if (!any) gfx_text(R + 1, 19 + d, "none   L: borrow 50k 10y", C_DARK, -1);

    /* the keys */
    gfx_text(R, R_END - 1, "D", C_HI, -1);  gfx_text(R + 2, R_END - 1, "dep", C_DIM, -1);
    gfx_text(R + 7, R_END - 1, "W", C_HI, -1);  gfx_text(R + 9, R_END - 1, "withdraw", C_DIM, -1);
    gfx_text(R + 19, R_END - 1, "L", C_HI, -1); gfx_text(R + 21, R_END - 1, "borrow", C_DIM, -1);
    gfx_text(R + 29, R_END - 1, "R", C_HI, -1); gfx_text(R + 31, R_END - 1, "repay", C_DIM, -1);
}

/* ===================== the bank on a big screen =====================
 * top: every bank side by side (pick one); middle: your credit, the chosen
 * bank's chart and its profile; bottom: your account there, its full rate
 * sheet and your term loans */
static float ret_over(int ai, int days) {
    if (ai < 0 || ai >= G.nassets) return 0;
    const Asset *a = &G.a[ai];
    int n = G.hist_n < days ? G.hist_n : days;
    if (n < 1) return 0;
    float c = bar_close(a, (G.hist_pos - n + HIST * 2) % HIST);
    return c > 0 ? a->price / c - 1 : 0;
}
static void sect(int row, int c0, int w, const char *t) {
    gfx_fill(c0 * CW, ROWY(row), w * CW, CH, C_PANEL);
    gfx_fill(c0 * CW, ROWY(row) + CH - 1, w * CW, 1, C_DARK);
    gfx_text(c0 + 1, row, t, C_DIM, C_PANEL);
}
#define INSURED 250000.0
static void scr_bank_wide(void) {
    char a[32], b[32];
    int k = U.ksel;
    double eq = equity_of(OWNER_PLAYER), debt = bank_debt();

    /* ---- every bank ---- */
    static const int CT[5] = { 3, 12, 24, 120, 360 };
    sect(2, 0, COLS, "");
    gfx_text(1, 2, "#  BANK                      TIED TO        STATUS       60D      1Y   SAVINGS     LINE      3M      1Y      2Y     10Y     30Y    YOUR SAVINGS     YOU OWE", C_DIM, C_PANEL);
    for (int i = 0; i < NBANKS; i++) {
        int r = 3 + i, on = i == k;
        if (on) { gfx_fill(0, ROWY(r), COLS * CW, CH, C_SEL); gfx_fill(0, ROWY(r), 2, CH, C_HI); }
        int lend = bank_lending(i), st = bank_stress(i) > 0.004f;
        int sc = !lend ? C_DN : st ? C_ORANGE : C_UP;
        gfx_textf(1, r, on ? C_HI : C_FG, -1, "%d  %.24s", i + 1, bank_name(i));
        int ai = G.bk_ai[i] < G.nassets ? G.bk_ai[i] : -1;
        if (ai >= 0) gfx_textf(29, r, C_DIM, -1, "%-5s %s", G.a[ai].tk, G.bk_kind[i] == BK_STOCK ? "itself" : "fund");
        else gfx_text(29, r, "unlisted", C_DARK, -1);
        gfx_fill(44 * CW + 1, ROWY(r) + 4, 4, 4, sc);
        gfx_text(46, r, !lend ? "no loans" : st ? "stressed" : "sound", sc, -1);
        float h = bank_health(i), y1 = ret_over(ai, DAYS_PER_YEAR);
        fmt_pct(a, h); gfx_textf(57, r, pct_color(h), -1, "%7s", a);
        fmt_pct(a, y1); gfx_textf(65, r, pct_color(y1), -1, "%7s", a);
        gfx_textf(73, r, C_UP, -1, "%8.2f%%", bank_dep_rate(i) * 100);
        gfx_textf(82, r, C_ORANGE, -1, "%8.2f%%", bank_line_rate(i) * 100);
        for (int j = 0; j < 5; j++) gfx_textf(91 + j * 8, r, C_FG, -1, "%7.2f%%", bank_term_rate(i, CT[j]) * 100);
        if (G.bk_dep[i] > 0) { fmt_money(a, G.bk_dep[i]); gfx_textf(131, r, C_UP, -1, "%15s", a); }
        else gfx_text(145, r, "-", C_DARK, -1);
        if (bank_debt_at(i) > 0) { fmt_money(a, bank_debt_at(i)); gfx_textf(147, r, C_ORANGE, -1, "%12s", a); }
        else if (COLS > 158) gfx_text(158, r, "-", C_DARK, -1);
    }
    int m0 = 4 + NBANKS;                    /* the middle band */
    int b0 = R_END - 16;                    /* the bottom band */
    if (b0 < m0 + 10) b0 = m0 + 10;

    /* ---- middle left: your credit ---- */
    const int LW = 30;
    sect(m0, 0, LW, "YOUR CREDIT");
    int g = credit_grade();
    int gc = g >= CR_B ? C_DN : g >= CR_BB ? C_ORANGE : C_UP;
    const char *gn = credit_name(g);
    for (int i = 0; gn[i]; i++) gfx_char_scaled(CW + i * CW * 3, ROWY(m0 + 1) + 2, gn[i], 3, gc);
    if (G.bank_free) gfx_text(12, m0 + 2, "rates off", C_MAG, -1);
    double lim = credit_limit();
    int r = m0 + 5;
    fmt_money(a, debt);  gfx_text(1, r, "Borrowed", C_DIM, -1); gfx_textf(LW - 1 - (int)strlen(a), r, C_FG, -1, "%s", a); r++;
    fmt_money(a, lim);   gfx_text(1, r, "Limit", C_DIM, -1);    gfx_textf(LW - 1 - (int)strlen(a), r, C_DIM, -1, "%s", a); r++;
    {
        double f = lim > 0 ? debt / lim : debt > 0; if (f > 1) f = 1;
        int x = CW, y = ROWY(r) + 3, w = (LW - 2) * CW;
        gfx_fill(x, y, w, 5, C_DARK);
        if (f > 0) gfx_fill(x, y, (int)(w * f) < 2 ? 2 : (int)(w * f), 5, f > 0.8 ? C_DN : C_ORANGE);
        r++;
    }
    fmt_money(a, borrow_room()); gfx_text(1, r, "Room", C_DIM, -1); gfx_textf(LW - 1 - (int)strlen(a), r, C_UP, -1, "%s", a); r++;
    fmt_money(a, bank_deposits()); gfx_text(1, r, "Saved, all banks", C_DIM, -1); gfx_textf(LW - 1 - (int)strlen(a), r, C_UP, -1, "%s", a); r++;
    fmt_money(a, eq); gfx_text(1, r, "Net worth", C_DIM, -1); gfx_textf(LW - 1 - (int)strlen(a), r, C_FG, -1, "%s", a); r++;
    if (debt > 0) {
        fmt_money(a, debt / 3);
        gfx_text(1, r, "Margin call below", C_DIM, -1); gfx_textf(LW - 1 - (int)strlen(a), r, eq < debt / 2 ? C_DN : C_FG, -1, "%s", a); r++;
        fmt_pct(a, (float)(debt / (eq > 1 ? eq : 1)));
        gfx_text(1, r, "Debt / net worth", C_DIM, -1); gfx_textf(LW - 1 - (int)strlen(a) + 1, r, C_FG, -1, "%s", a + 1); r++;
    }
    if (G.loan_calls) gfx_textf(1, r++, C_DN, -1, "%d margin call%s", G.loan_calls, G.loan_calls == 1 ? "" : "s");
    gfx_fill(LW * CW - 3, ROWY(m0), 1, ROWY(b0) - ROWY(m0) - 2, C_DARK);

    /* ---- middle: the chosen bank's chart ---- */
    const int PW = 40;                      /* the profile pane on the right */
    int c0 = LW, cw = COLS - LW - PW;
    int ai = G.bk_ai[k] < G.nassets ? G.bk_ai[k] : -1;
    sect(m0, c0, cw, "");
    gfx_textf(c0 + 1, m0, C_HI, C_PANEL, "%d  %.40s", k + 1, bank_name(k));
    if (G.bk_dep_fix[k] > 0 || G.bk_loan_fix[k] > 0) gfx_text(c0 + cw - 7, m0, "fixed", C_MAG, C_PANEL);
    if (ai >= 0) {
        const Asset *t = &G.a[ai];
        fmt_price(a, t->price);
        gfx_textf(c0 + 1, m0 + 1, C_DIM, -1, "%s %s  %s", G.bk_kind[k] == BK_STOCK ? "listed as" : "follows the fund", t->tk, a);
        gfx_text(c0 + cw - 14, m0 + 1, "one year", C_DARK, -1);
        draw_chart(c0 * CW + 2, ROWY(m0 + 2), cw * CW - 6, (b0 - m0 - 3) * CH, ai, DAYS_PER_YEAR, 0);
    } else gfx_text(c0 + 1, m0 + 2, "A private, unlisted bank: it follows the whole market.", C_DIM, -1);

    /* ---- middle right: its profile ---- */
    int p0 = COLS - PW;
    sect(m0, p0, PW, "PROFILE");
    gfx_fill(p0 * CW - 3, ROWY(m0), 1, ROWY(b0) - ROWY(m0) - 2, C_DARK);
    r = m0 + 1;
    {
        int lend = bank_lending(k);
        float stv = bank_stress(k), h = bank_health(k);
        gfx_text(p0 + 1, r, "Kind", C_DIM, -1);
        gfx_text(p0 + 14, r++, ai < 0 ? "private" : G.bk_kind[k] == BK_STOCK ? "listed bank" : "private, fund", C_FG, -1);
        gfx_text(p0 + 1, r, "Lending", C_DIM, -1);
        gfx_text(p0 + 14, r++, lend ? (stv > 0.004f ? "yes, stressed" : "yes") : "stopped", lend ? (stv > 0.004f ? C_ORANGE : C_UP) : C_DN, -1);
        fmt_pct(a, h); gfx_text(p0 + 1, r, "Health 60d", C_DIM, -1); gfx_text(p0 + 14, r++, a, pct_color(h), -1);
        gfx_text(p0 + 1, r, "Stress", C_DIM, -1); gfx_textf(p0 + 14, r++, stv > 0 ? C_ORANGE : C_DIM, -1, "+%.2f%% on rates", stv * 100);
        gfx_text(p0 + 1, r, "Its margins", C_DIM, -1);
        gfx_textf(p0 + 14, r++, C_FG, -1, "dep %+.2f  loan %+.2f", G.bk_dep_off[k] * 100, G.bk_loan_off[k] * 100);
        if (G.bk_dep_fix[k] > 0 || G.bk_loan_fix[k] > 0) gfx_textf(p0 + 1, r++, C_MAG, -1, "Fixed by admin: dep %.2f loan %.2f", G.bk_dep_fix[k] * 100, G.bk_loan_fix[k] * 100);
        r++;
        if (ai >= 0) {
            const Asset *t = &G.a[ai];
            float d1 = t->prev_close > 0 ? t->price / t->prev_close - 1 : 0;
            fmt_pct(a, d1);  gfx_text(p0 + 1, r, "Today", C_DIM, -1); gfx_text(p0 + 14, r++, a, pct_color(d1), -1);
            float m1 = ret_over(ai, 20); fmt_pct(a, m1); gfx_text(p0 + 1, r, "20 days", C_DIM, -1); gfx_text(p0 + 14, r++, a, pct_color(m1), -1);
            float y1 = ret_over(ai, DAYS_PER_YEAR); fmt_pct(a, y1); gfx_text(p0 + 1, r, "1 year", C_DIM, -1); gfx_text(p0 + 14, r++, a, pct_color(y1), -1);
            if (!t->etf) {
                if (t->distress) gfx_textf(p0 + 1, r++, C_DN, -1, "In a debt crisis: %d days", t->distress);
            }
            r++;
            if (b0 - 1 - r >= 9) fund_lines(ai, p0 + 1, r, b0 - 1);
            else if (!t->etf) { fmt_money(a, (double)t->price * t->shares * 1e6); gfx_text(p0 + 1, r, "Market cap", C_DIM, -1); gfx_text(p0 + 14, r++, a, C_FG, -1); }
        }
    }

    /* ---- bottom: your account here ---- */
    int aw = 44, rw = 46;
    sect(b0, 0, aw, "YOUR ACCOUNT HERE");
    r = b0 + 1;
    fmt_money(a, G.bk_dep[k]);  gfx_text(1, r, "Savings", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, G.bk_dep[k] > 0 ? C_UP : C_DARK, -1, "%s", a);
    fmt_money(a, G.bk_earned[k]); gfx_text(1, r, "Interest earned", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, C_UP, -1, "%s", a);
    fmt_money(a, G.bk_dep[k] * bank_dep_rate(k) / 12); gfx_text(1, r, "Earning a month", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, C_DIM, -1, "%s", a);
    {
        double ins = G.bk_dep[k] < INSURED ? G.bk_dep[k] : INSURED, risk = G.bk_dep[k] - ins;
        fmt_money(a, ins); gfx_text(1, r, "Insured (to $250K)", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, C_DIM, -1, "%s", a);
        fmt_money(a, risk); gfx_text(1, r, "At risk if it fails", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, risk > 0 ? C_ORANGE : C_DARK, -1, "%s", a);
    }
    r++;
    fmt_money(a, G.bk_line[k]); gfx_text(1, r, "Credit line owed", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, G.bk_line[k] > 0 ? C_ORANGE : C_DARK, -1, "%s", a);
    fmt_money(a, G.bk_line[k] * bank_line_rate(k) / 12); gfx_text(1, r, "Line interest a month", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, C_DIM, -1, "%s", a);
    fmt_money(a, bank_debt_at(k)); gfx_text(1, r, "All owed here", C_DIM, -1); gfx_textf(aw - 2 - (int)strlen(a), r++, bank_debt_at(k) > 0 ? C_ORANGE : C_DARK, -1, "%s", a);

    /* ---- bottom middle: the full rate sheet ---- */
    int s0 = aw;
    sect(b0, s0, rw, "RATE SHEET          RATE   A MONTH ON $100K");
    static const int TM[11] = { 3, 6, 12, 24, 36, 60, 84, 120, 180, 240, 360 };
    r = b0 + 1;
    gfx_text(s0 + 1, r, "Savings", C_DIM, -1); gfx_textf(s0 + 18, r++, C_UP, -1, "%6.2f%%", bank_dep_rate(k) * 100);
    gfx_text(s0 + 1, r, "Credit line", C_DIM, -1); gfx_textf(s0 + 18, r++, C_ORANGE, -1, "%6.2f%%", bank_line_rate(k) * 100);
    for (int i = 0; i < 11 && r < R_END - 1; i++) {
        float rt = bank_term_rate(k, TM[i]);
        double mr = rt / 12.0, pay = mr > 0 ? 100000 * mr / (1 - pow(1 + mr, -TM[i])) : 100000.0 / TM[i];
        gfx_text(s0 + 1, r, "Fixed", C_DIM, -1);
        gfx_text(s0 + 7, r, term_txt(TM[i] * DAYS_PER_MONTH), C_FG, -1);
        gfx_textf(s0 + 18, r, C_FG, -1, "%6.2f%%", rt * 100);
        fmt_money(a, pay); gfx_textf(s0 + 28, r++, C_DIM, -1, "%12s", a);
    }
    gfx_fill(s0 * CW - 3, ROWY(b0), 1, ROWY(R_END - 1) - ROWY(b0), C_DARK);

    /* ---- bottom right: term loans, every bank ---- */
    int t0 = aw + rw, tw = COLS - t0;
    sect(b0, t0, tw, "TERM LOANS        OWED     RATE   PAYMENT       NEXT  ENDS");
    gfx_fill(t0 * CW - 3, ROWY(b0), 1, ROWY(R_END - 1) - ROWY(b0), C_DARK);
    r = b0 + 1; int any = 0;
    for (int j = 0; j < MAX_TLOANS; j++) {
        if (G.tl_amt[j] <= 0) continue;
        any = 1;
        int here = G.tl_bank[j] == k;
        gfx_textf(t0 + 1, r, here ? C_HI : C_DIM, -1, "@%d %-5s", G.tl_bank[j] + 1, term_txt(G.tl_days[j]));
        fmt_money(a, G.tl_amt[j]); gfx_textf(t0 + 11, r, C_ORANGE, -1, "%13s", a);
        gfx_textf(t0 + 26, r, C_DIM, -1, "%5.2f%%", G.tl_rate[j] * 100);
        if (G.tl_pay[j] == TP_END) gfx_text(t0 + 34, r, "at the end", C_DIM, -1);
        else { fmt_money(b, tloan_payment(j)); gfx_textf(t0 + 34, r, C_FG, -1, "%-12s", b); gfx_text(t0 + 47, r, G.tl_pay[j] == TP_MONTH ? "mo" : "yr", C_DARK, -1); }
        gfx_textf(t0 + 50, r, C_DIM, -1, "%-5s", left_txt(tloan_next_due(j)));
        gfx_textf(t0 + 56, r, C_DIM, -1, "%s", left_txt(G.tl_start[j] + G.tl_days[j] - G.day));
        r++;
    }
    if (!any) gfx_text(t0 + 1, r++, "None.  L then e.g. 50k 10y to borrow", C_DARK, -1);
    r++;
    gfx_text(t0 + 1, r++, "Up to four fixed-rate loans, from any bank.", C_DARK, -1);
    gfx_text(t0 + 1, r++, "All debt together stays under your limit.", C_DARK, -1);

    /* the keys */
    int kr = R_END - 1, kc = 1;
    static const char *const KEYS[][2] = { { "Up/Dn", "pick a bank" }, { "D", "deposit" }, { "W", "withdraw" }, { "L", "borrow" }, { "R", "repay" } };
    for (int i = 0; i < 5; i++) {
        gfx_text(kc, kr, KEYS[i][0], C_HI, -1); kc += (int)strlen(KEYS[i][0]) + 1;
        gfx_text(kc, kr, KEYS[i][1], C_DIM, -1); kc += (int)strlen(KEYS[i][1]) + 3;
    }
}

int key_bank(int k) {
    switch (k) {
    case K_LEFT: case K_UP: U.ksel = (U.ksel + NBANKS - 1) % NBANKS; return 1;
    case K_RIGHT: case K_DOWN: U.ksel = (U.ksel + 1) % NBANKS; return 1;
    case 'd': case 'D': prefill("deposit "); return 1;
    case 'w': case 'W': prefill("withdraw "); return 1;
    case 'l': case 'L': prefill("borrow "); return 1;
    case 'r': case 'R': prefill("repay "); return 1;
    }
    return 0;
}
