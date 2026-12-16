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

void scr_bank(void) {
    char a[24], b[24], c[24];
    if (U.ksel < 0 || U.ksel >= NBANKS) U.ksel = 0;
    int k = U.ksel;

    /* the three banks, as tabs */
    gfx_rows(2, 1, C_PANEL);
    for (int i = 0; i < NBANKS; i++) {
        char nm[20]; snprintf(nm, sizeof nm, "%d %.14s", i + 1, bank_name(i));
        int x = i * 18, on = i == k;
        if (on) { gfx_round(x * CW, ROWY(2), ((int)strlen(nm) + 1) * CW, CH - 1, C_HI); gfx_text_px(x * CW + 3, ROWY(2), nm, C_BG, -1); }
        else gfx_text(x, 2, nm, bank_lending(i) ? C_DIM : C_DN, C_PANEL);
    }
    /* what it is tied to, and how it is doing */
    float h = bank_health(k);
    int lend = bank_lending(k), stressed = bank_stress(k) > 0.004f;
    if (G.bk_ai[k] < G.nassets) {
        const Asset *t = &G.a[G.bk_ai[k]];
        fmt_price(a, t->price);
        gfx_textf(0, 3, C_DIM, -1, "%s %s", G.bk_kind[k] == BK_STOCK ? "Listed as" : "Follows", t->tk);
        gfx_text(G.bk_kind[k] == BK_STOCK ? 15 : 13, 3, a, C_FG, -1);
        gfx_textf(26, 3, pct_color(h), -1, "60d %+.1f%%", h * 100);
    } else gfx_text(0, 3, "Unlisted bank", C_DIM, -1);
    gfx_text(41, 3, !lend ? "NOT LENDING" : stressed ? "STRESSED" : "SOUND", !lend ? C_DN : stressed ? C_ORANGE : C_UP, -1);
    gfx_textf(0, 4, C_FG, -1, "Deposit %.2f%%   Credit line %.2f%%", bank_dep_rate(k) * 100, bank_line_rate(k) * 100);
    if (G.bk_dep_fix[k] > 0 || G.bk_loan_fix[k] > 0) gfx_text(44, 4, "(fixed)", C_MAG, -1);
    static const int T[4] = { 12, 60, 120, 360 };
    gfx_text(0, 5, "Fixed", C_DIM, -1);
    for (int i = 0; i < 4; i++) gfx_textf(6 + i * 11, 5, C_FG, -1, "%dy %.2f%%", T[i] / 12, bank_term_rate(k, T[i]) * 100);

    /* you at this bank */
    gfx_rows(7, 1, C_PANEL);
    gfx_text(0, 7, " YOU HERE", C_HI, C_PANEL);
    fmt_money(a, G.bk_dep[k]); fmt_money(b, G.bk_earned[k]);
    gfx_textf(1, 8, C_FG, -1, "Deposit %-16s earned ", a); gfx_text(33, 8, b, C_UP, -1);
    fmt_money(a, G.bk_line[k]); fmt_money(c, bank_debt_at(k) - G.bk_line[k]);
    gfx_textf(1, 9, G.bk_line[k] > 0 ? C_ORANGE : C_DIM, -1, "Line    %-16s term loans %s", a, c);

    /* all three side by side */
    gfx_rows(11, 1, C_PANEL);
    gfx_text(0, 11, " ALL BANKS        DEP%   LINE%    DEPOSIT     OWED", C_HI, C_PANEL);
    for (int i = 0; i < NBANKS; i++) {
        int row = 12 + i, bg = i == k ? C_SEL : -1;
        if (i == k) hl_row(row, C_SEL);
        short_money(a, G.bk_dep[i]); short_money(b, bank_debt_at(i));
        gfx_textf(1, row, bank_lending(i) ? C_FG : C_DN, bg, "%d %-13.13s", i + 1, bank_name(i));
        gfx_textf(17, row, C_FG, bg, "%5.2f  %6.2f %10s %8s", bank_dep_rate(i) * 100, bank_line_rate(i) * 100, a, b);
    }
    fmt_money(a, bank_deposits());
    gfx_textf(1, 15, C_DIM, -1, "Total deposits %s   cash earns %.2f%%", a, savings_rate() * 100);

    /* term loans, wherever they are */
    gfx_rows(16, 1, C_PANEL);
    gfx_text(0, 16, " TERM LOANS  bank term     owed    rate  payment", C_HI, C_PANEL);
    int row = 17, any = 0;
    for (int j = 0; j < MAX_TLOANS; j++) {
        if (G.tl_amt[j] <= 0) continue;
        any = 1;
        char pl[24], ps[16];
        if (G.tl_pay[j] == TP_END) snprintf(pl, sizeof pl, "at end %s", left_txt(tloan_next_due(j)));
        else { short_money(ps, tloan_payment(j)); snprintf(pl, sizeof pl, "%s/%s %s", ps, G.tl_pay[j] == TP_YEAR ? "yr" : "mo", left_txt(tloan_next_due(j))); }
        short_money(a, G.tl_amt[j]);
        gfx_textf(1, row, C_ORANGE, -1, "%d  %d    %-5s %9s  %5.2f%%  %s", row - 16, G.tl_bank[j] + 1, term_txt(G.tl_days[j]), a, G.tl_rate[j] * 100, pl);
        row++;
    }
    if (!any) gfx_text(1, 17, "None. e.g. borrow 50k 10y monthly", C_DIM, -1);

    /* your credit, across all banks */
    gfx_rows(21, 1, C_PANEL);
    int g = credit_grade();
    fmt_money(a, credit_limit()); fmt_money(b, borrow_room());
    gfx_textf(0, 21, C_HI, C_PANEL, " CREDIT %-3s limit %s room %s", credit_name(g), a, b);
    double eq = equity_of(OWNER_PLAYER), debt = bank_debt();
    if (debt > 0) {
        fmt_money(a, debt); fmt_money(b, debt / 3);
        gfx_textf(1, 22, C_ORANGE, -1, "Debt %s  (%.0f%% of equity)", a, eq > 0 ? debt / eq * 100 : 999.0);
        gfx_textf(1, 23, eq < debt / 2 ? C_DN : C_DIM, -1, "Margin call if equity < %s", b);
    } else gfx_text(1, 22, g == CR_CCC ? "Grade CCC: no bank will lend" : "No debt. L to borrow.", C_DIM, -1);
    if (G.loan_calls) gfx_textf(40, 23, C_DN, -1, "calls: %d", G.loan_calls);
    if (G.bank_free) gfx_text(40, 22, "no interest", C_MAG, -1);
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
