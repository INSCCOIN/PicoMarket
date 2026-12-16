/* Bank screen: deposits, the credit line and the rate sheet. */
#include <string.h>
#include <stdio.h>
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
    if (v >= 1e9) sprintf(o, "$%.2fB", v / 1e9);
    else if (v >= 1e6) sprintf(o, "$%.2fM", v / 1e6);
    else if (v >= 1e4) sprintf(o, "$%.1fK", v / 1e3);
    else sprintf(o, "$%.0f", v);
}

/* a filled bar w columns wide at (col,row), f of it lit */
static void bar(int col, int row, int w, double f, int c) {
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    int x = col * CW, y = ROWY(row) + CH / 2 - 2, pw = w * CW;
    gfx_fill(x, y, pw, 4, C_DARK);
    if (f > 0) gfx_fill(x, y, (int)(pw * f) < 2 ? 2 : (int)(pw * f), 4, c);
}

void scr_bank(void) {
    char a[24], b[24];
    if (U.ksel < 0 || U.ksel >= NBANKS) U.ksel = 0;
    int k = U.ksel;
    double eq = equity_of(OWNER_PLAYER), debt = bank_debt();

    /* the totals across all three */
    short_money(a, bank_deposits()); short_money(b, debt);
    gfx_text(1, 2, "SAVED", C_DIM, -1); gfx_text(7, 2, a, C_UP, -1);
    gfx_text(16, 2, "OWED", C_DIM, -1); gfx_text(21, 2, b, debt > 0 ? C_ORANGE : C_FG, -1);
    gfx_textf(30, 2, C_DIM, -1, "idle cash earns %.2f%%", savings_rate() * 100);

    /* three cards, side by side */
    for (int i = 0; i < NBANKS; i++) {
        int col = i * 18, on = i == k;
        int lend = bank_lending(i), st = bank_stress(i) > 0.004f;
        gfx_box(col * CW + 1, ROWY(3) + 1, 17 * CW - 2, 7 * CH - 2, on ? C_HI : C_DARK);
        if (on) gfx_fill(col * CW + 2, ROWY(3) + 2, 17 * CW - 4, CH - 1, C_HI);
        gfx_textf(col + 1, 3, on ? C_BG : C_FG, -1, "%d %.13s", i + 1, bank_name(i));
        gfx_text(col + 1, 4, !lend ? "NOT LENDING" : st ? "STRESSED" : "SOUND", !lend ? C_DN : st ? C_ORANGE : C_UP, -1);
        if (G.bk_ai[i] < G.nassets) {
            float h = bank_health(i);
            gfx_text(col + 1, 5, G.a[G.bk_ai[i]].tk, G.bk_kind[i] == BK_STOCK ? C_FG : C_DIM, -1);
            gfx_textf(col + 8, 5, pct_color(h), -1, "%+6.1f%%", h * 100);
        } else gfx_text(col + 1, 5, "unlisted", C_DIM, -1);
        gfx_textf(col + 1, 6, C_DIM, -1, "dep"); gfx_textf(col + 9, 6, C_UP, -1, "%5.2f%%", bank_dep_rate(i) * 100);
        gfx_textf(col + 1, 7, C_DIM, -1, "line"); gfx_textf(col + 9, 7, C_ORANGE, -1, "%5.2f%%", bank_line_rate(i) * 100);
        short_money(a, G.bk_dep[i]); short_money(b, bank_debt_at(i));
        gfx_text(col + 1, 8, "in", C_DIM, -1);  gfx_textf(col + 5, 8, G.bk_dep[i] > 0 ? C_UP : C_DARK, -1, "%10s", a);
        gfx_text(col + 1, 9, "owe", C_DIM, -1); gfx_textf(col + 5, 9, bank_debt_at(i) > 0 ? C_ORANGE : C_DARK, -1, "%10s", b);
    }

    /* the selected bank, in more detail */
    gfx_rows(11, 1, C_PANEL);
    gfx_textf(1, 11, C_HI, C_PANEL, "%.24s", bank_name(k));
    if (G.bk_ai[k] < G.nassets) {
        fmt_price(a, G.a[G.bk_ai[k]].price);
        gfx_textf(27, 11, C_DIM, C_PANEL, "%s %s %s", G.bk_kind[k] == BK_STOCK ? "is" : "follows", G.a[G.bk_ai[k]].tk, a);
    }
    if (G.bk_dep_fix[k] > 0 || G.bk_loan_fix[k] > 0) gfx_text(COLS - 6, 11, "fixed", C_MAG, C_PANEL);
    static const int T[4] = { 12, 60, 120, 360 };
    gfx_text(1, 12, "Term loans", C_DIM, -1);
    for (int i = 0; i < 4; i++) {
        gfx_textf(12 + i * 10, 12, C_DIM, -1, "%dy", T[i] / 12);
        gfx_textf(16 + i * 10, 12, C_FG, -1, "%.2f%%", bank_term_rate(k, T[i]) * 100);
    }
    fmt_money(a, G.bk_earned[k]);
    gfx_text(1, 13, "Earned here", C_DIM, -1); gfx_text(13, 13, a, C_UP, -1);
    fmt_money(a, G.bk_line[k]);
    gfx_text(27, 13, "Line", C_DIM, -1); gfx_text(32, 13, a, G.bk_line[k] > 0 ? C_ORANGE : C_DARK, -1);

    /* term loans, at any bank */
    gfx_rows(14, 1, C_PANEL);
    gfx_text(1, 14, "YOUR TERM LOANS", C_HI, C_PANEL);
    gfx_text(18, 14, "bank term    owed   rate  next", C_DIM, C_PANEL);
    int row = 15, any = 0;
    for (int j = 0; j < MAX_TLOANS; j++) {
        if (G.tl_amt[j] <= 0) continue;
        any = 1;
        char pl[24], ps[16];
        if (G.tl_pay[j] == TP_END) snprintf(pl, sizeof pl, "all %s", left_txt(tloan_next_due(j)));
        else { short_money(ps, tloan_payment(j)); snprintf(pl, sizeof pl, "%s %s", ps, left_txt(tloan_next_due(j))); }
        short_money(a, G.tl_amt[j]);
        gfx_textf(1, row, C_DIM, -1, "%d", row - 14);
        gfx_textf(20, row, C_FG, -1, "%d  %-5s", G.tl_bank[j] + 1, term_txt(G.tl_days[j]));
        gfx_textf(30, row, C_ORANGE, -1, "%7s", a);
        gfx_textf(38, row, C_FG, -1, "%5.2f", G.tl_rate[j] * 100);
        gfx_textf(44, row, C_DIM, -1, "%.9s", pl);
        gfx_text(3, row, G.tl_pay[j] == TP_END ? "at end" : G.tl_pay[j] == TP_YEAR ? "yearly" : "monthly", C_DIM, -1);
        row++;
    }
    if (!any) gfx_text(1, 15, "None.  borrow 50k 10y monthly", C_DARK, -1);

    /* credit: the grade ladder, how much of the limit is used, the call level */
    gfx_rows(19, 1, C_PANEL);
    gfx_text(1, 19, "CREDIT", C_HI, C_PANEL);
    int g = credit_grade(), x = 9;
    for (int i = CR_AAA; i <= CR_CCC; i++) {
        const char *n = credit_name(i); int len = (int)strlen(n);
        if (i == g) { gfx_round(x * CW - 2, ROWY(19), (len + 1) * CW - 2, CH - 1, i >= CR_B ? C_DN : i >= CR_BB ? C_ORANGE : C_UP); gfx_text(x, 19, n, C_BG, -1); }
        else gfx_text(x, 19, n, C_DIM, C_PANEL);
        x += len + 2;
    }
    if (G.bank_free) gfx_text(COLS - 12, 19, "no interest", C_MAG, C_PANEL);
    double lim = credit_limit();
    fmt_money(a, debt); fmt_money(b, lim);
    gfx_text(1, 20, "Used", C_DIM, -1);
    bar(6, 20, 14, lim > 0 ? debt / lim : debt > 0, debt > lim * 0.8 ? C_DN : C_ORANGE);
    gfx_textf(21, 20, C_FG, -1, "%s of %s", a, b);
    fmt_money(a, borrow_room());
    gfx_text(1, 21, "Room", C_DIM, -1); gfx_text(6, 21, a, C_UP, -1);
    if (debt > 0) {
        fmt_money(b, debt / 3);
        gfx_textf(21, 21, C_DIM, -1, "debt %.0f%% of equity", eq > 0 ? debt / eq * 100 : 999.0);
        gfx_text(1, 22, "Margin call if equity <", C_DIM, -1);
        gfx_text(25, 22, b, eq < debt / 2 ? C_DN : C_FG, -1);
    } else gfx_text(1, 22, g == CR_CCC ? "Grade CCC: no bank will lend" : "No debt.", C_DIM, -1);
    if (G.loan_calls) gfx_textf(COLS - 9, 22, C_DN, -1, "calls %d", G.loan_calls);

    /* the keys, on screen */
    gfx_text(1, 23, "</>", C_HI, -1); gfx_text(5, 23, "bank", C_DIM, -1);
    gfx_text(11, 23, "D", C_HI, -1); gfx_text(13, 23, "deposit", C_DIM, -1);
    gfx_text(22, 23, "W", C_HI, -1); gfx_text(24, 23, "withdraw", C_DIM, -1);
    gfx_text(34, 23, "L", C_HI, -1); gfx_text(36, 23, "borrow", C_DIM, -1);
    gfx_text(44, 23, "R", C_HI, -1); gfx_text(46, 23, "repay", C_DIM, -1);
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
