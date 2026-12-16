/* Bank screen: deposits, the credit line and the rate sheet. */
#include <string.h>
#include <stdio.h>
#include "ui.h"

static void prefill(const char *s) {
    U.cmd_on = 1; snprintf(U.cmd, sizeof U.cmd, "%s", s); U.cmd_len = (int)strlen(U.cmd);
}
static const char *term_txt(int d) { return d >= DAYS_PER_YEAR ? "12m" : d >= 63 ? "3m" : "1m"; }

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

    gfx_rows(6, 1, C_PANEL);
    gfx_text(0, 6, " DEPOSITS  #  TERM     AMOUNT   RATE   DUE    VALUE", C_HI, C_PANEL);
    int any = 0;
    if (U.ksel < 0 || U.ksel >= MAX_DEPOSITS) U.ksel = 0;
    for (int k = 0; k < MAX_DEPOSITS; k++) {
        int row = 7 + k, sel = k == U.ksel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        if (G.dep_amt[k] <= 0) { gfx_textf(11, row, C_DARK, bg, "%d  -- empty --", k + 1); continue; }
        any = 1;
        int left = G.dep_start[k] + G.dep_days[k] - G.day;
        fmt_money(a, G.dep_amt[k]); fmt_money(b, deposit_value(k));
        gfx_textf(11, row, C_FG, bg, "%d  %-4s %10s %5.2f%% %3dd %9s", k + 1, term_txt(G.dep_days[k]),
                  a, G.dep_rate[k] * 100, left < 0 ? 0 : left, b);
    }
    fmt_money(a, deposits_total());
    gfx_textf(1, 13, any ? C_FG : C_DIM, -1, any ? "Total on deposit %s" : "No deposits. D to open one.", a);

    gfx_rows(15, 1, C_PANEL);
    int g = credit_grade();
    gfx_textf(0, 15, C_HI, C_PANEL, " LOAN   credit grade %s", credit_name(g));
    fmt_money(a, G.loan); fmt_money(b, credit_limit()); fmt_money(c, borrow_room());
    gfx_textf(1, 16, G.loan > 0 ? C_ORANGE : C_FG, -1, "Balance %-14s rate %.2f%%", a, loan_rate() * 100);
    gfx_textf(1, 17, C_FG, -1, "Limit %-16s room %s", b, c);
    double eq = equity_of(OWNER_PLAYER);
    if (G.loan > 0) {
        fmt_money(a, G.loan / 3);
        gfx_textf(1, 18, eq < G.loan / 2 ? C_DN : C_DIM, -1, "Loan/equity %.0f%%  call if equity < %s", eq > 0 ? G.loan / eq * 100 : 999.0, a);
    } else gfx_text(1, 18, g == CR_CCC ? "Grade CCC: no new lending" : "No loan. L to borrow.", C_DIM, -1);
    if (G.loan_calls) gfx_textf(1, 19, C_DN, -1, "Loan margin calls: %d", G.loan_calls);

    gfx_rows(21, 1, C_PANEL);
    gfx_text(0, 21, " RATES", C_HI, C_PANEL);
    gfx_textf(1, 22, C_FG, -1, "Policy %.2f%%  Savings %.2f%%  Loan %.2f%%",
              (G.m.rate > 0 ? G.m.rate : 0) * 100, savings_rate() * 100, loan_rate() * 100);
    gfx_textf(1, 23, C_CYAN, -1, "Term  1m %.2f%%   3m %.2f%%   12m %.2f%%",
              term_rate(21) * 100, term_rate(63) * 100, term_rate(DAYS_PER_YEAR) * 100);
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
