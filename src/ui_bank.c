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

void scr_bank(void) {
    char a[24], b[24], c[24];
    Account *p = &G.acc[0];
    gfx_rows(2, 1, C_PANEL);
    gfx_text(0, 2, " ACCOUNT", C_HI, C_PANEL);
    fmt_money(a, p->cash); fmt_money(b, free_cash(OWNER_PLAYER));
    gfx_textf(1, 3, C_FG, -1, "Cash %-16s Free cash %s", a, b);
    fmt_money(a, G.bank_int_in); fmt_money(b, G.bank_int_out);
    gfx_textf(1, 4, C_DIM, -1, "Savings %.2f%%  earned ", savings_rate() * 100);
    gfx_text(25, 4, a, C_UP, -1);
    gfx_text(38, 4, "paid ", C_DIM, -1); gfx_text(43, 4, b, C_DN, -1);

    gfx_rows(5, 1, C_PANEL);
    gfx_text(0, 5, " DEPOSIT TERM       AMOUNT   RATE  LEFT        VALUE", C_HI, C_PANEL);
    int any = 0;
    if (U.ksel < 0 || U.ksel >= MAX_DEPOSITS) U.ksel = 0;
    for (int k = 0; k < MAX_DEPOSITS; k++) {
        int row = 6 + k, sel = k == U.ksel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        if (G.dep_amt[k] <= 0) { gfx_textf(1, row, C_DARK, bg, "%d     -- empty --", k + 1); continue; }
        any = 1;
        fmt_money(a, G.dep_amt[k]); fmt_money(b, deposit_value(k));
        gfx_textf(1, row, C_FG, bg, "%d       %-4s %12s %5.2f%% %5s %12s", k + 1, term_txt(G.dep_days[k]),
                  a, G.dep_rate[k] * 100, left_txt(G.dep_start[k] + G.dep_days[k] - G.day), b);
    }
    fmt_money(a, deposits_total());
    gfx_textf(1, 12, any ? C_FG : C_DIM, -1, any ? "Total on deposit %s" : "No deposits. D to open one.", a);

    gfx_rows(13, 1, C_PANEL);
    int g = credit_grade();
    gfx_textf(0, 13, C_HI, C_PANEL, " LOANS  credit grade %s", credit_name(g));
    fmt_money(b, credit_limit()); fmt_money(c, borrow_room());
    gfx_textf(1, 14, C_FG, -1, "Limit %-16s room %s", b, c);
    fmt_money(a, G.loan);
    gfx_textf(1, 15, G.loan > 0 ? C_ORANGE : C_DIM, -1, "Line  %-14s %5.2f%% floating", a, loan_rate() * 100);
    int row = 16;
    for (int k = 0; k < MAX_TLOANS; k++) {
        if (G.tl_amt[k] <= 0) continue;
        fmt_money(a, G.tl_amt[k]);
        char pl[40], ps[24];
        if (G.tl_pay[k] == TP_END) strcpy(pl, "all at end");
        else {
            double v = tloan_payment(k);
            if (v >= 1e6) snprintf(ps, sizeof ps, "$%.1fM", v / 1e6);
            else if (v >= 1e4) snprintf(ps, sizeof ps, "$%.1fK", v / 1e3);
            else snprintf(ps, sizeof ps, "$%.0f", v);
            snprintf(pl, sizeof pl, "%s/%s %s", ps, G.tl_pay[k] == TP_YEAR ? "yr" : "mo", left_txt(tloan_next_due(k)));
        }
        gfx_textf(1, row++, C_ORANGE, -1, "%-4s %-13s %5.2f%% %-17s", term_txt(G.tl_days[k]), a, G.tl_rate[k] * 100, pl);
    }
    double eq = equity_of(OWNER_PLAYER), debt = bank_debt();
    if (debt > 0) {
        fmt_money(a, debt / 3);
        gfx_textf(1, row++, eq < debt / 2 ? C_DN : C_DIM, -1, "Debt/equity %.0f%%  call if equity < %s", eq > 0 ? debt / eq * 100 : 999.0, a);
    } else gfx_text(1, row++, g == CR_CCC ? "Grade CCC: no new lending" : "No loans. L to borrow.", C_DIM, -1);
    if (G.loan_calls && row < 21) gfx_textf(1, row, C_DN, -1, "Loan margin calls: %d", G.loan_calls);

    gfx_rows(21, 1, C_PANEL);
    gfx_textf(0, 21, C_HI, C_PANEL, " RATES  policy %.2f%%  savings %.2f%%", (G.m.rate > 0 ? G.m.rate : 0) * 100, savings_rate() * 100);
    static const int T[5] = { 3, 12, 60, 120, 360 };
    gfx_text(1, 22, "Deposit", C_DIM, -1);
    gfx_text(1, 23, "Loan", C_DIM, -1);
    for (int i = 0; i < 5; i++) {
        int x = 9 + i * 9;
        gfx_textf(x, 22, C_FG, -1, "%s %.1f", term_txt(T[i] * DAYS_PER_MONTH), term_rate(T[i] * DAYS_PER_MONTH) * 100);
        gfx_textf(x, 23, C_FG, -1, "%s %.1f", term_txt(T[i] * DAYS_PER_MONTH), tloan_rate(T[i]) * 100);
    }
}

int key_bank(int k) {
    switch (k) {
    case K_UP: if (U.ksel > 0) U.ksel--; return 1;
    case K_DOWN: if (U.ksel < MAX_DEPOSITS - 1) U.ksel++; return 1;
    case 'd': case 'D': prefill("deposit "); return 1;
    case 'l': case 'L': prefill("borrow "); return 1;
    case 'r': case 'R': prefill("repay "); return 1;
    case 'x': case 'X': {
        char s[24]; snprintf(s, sizeof s, "withdraw %d", U.ksel + 1);
        run_command(s); return 1;
    }
    }
    return 0;
}
