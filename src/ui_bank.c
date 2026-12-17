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
    char a[24], b[24];
    if (U.ksel < 0 || U.ksel >= NBANKS) U.ksel = 0;
    int k = U.ksel;
    double eq = equity_of(OWNER_PLAYER), debt = bank_debt();
    const int R = 17;   /* the right pane starts here */
    int d = (R_END - 24) / 2;   /* extra rows on a big screen: half to the chart, half to the loans */

    /* ---- left: the three banks ---- */
    for (int i = 0; i < NBANKS; i++) {
        int r = 2 + i * 3, on = i == k;
        int lend = bank_lending(i), st = bank_stress(i) > 0.004f;
        int sc = !lend ? C_DN : st ? C_ORANGE : C_UP;
        if (on) { gfx_fill(0, ROWY(r), (R - 1) * CW, 3 * CH, C_PANEL); gfx_fill(0, ROWY(r), 3, 3 * CH, C_HI); }
        gfx_textf(1, r, on ? C_HI : C_FG, -1, "%d %.13s", i + 1, bank_name(i));
        gfx_fill(1 * CW + 1, ROWY(r + 1) + 3, 5, 5, sc);
        gfx_text(3, r + 1, !lend ? "no loans" : st ? "stressed" : "sound", sc, -1);
        gfx_textf(1, r + 2, C_DIM, -1, "%.2f/%.2f", bank_dep_rate(i) * 100, bank_line_rate(i) * 100);
        if (bank_debt_at(i) > 0) gfx_text(R - 5, r + 1, "owe", C_ORANGE, -1);
        else if (G.bk_dep[i] > 0) gfx_text(R - 5, r + 1, "dep", C_UP, -1);
    }
    gfx_text(1, 11, "dep/line %", C_DARK, -1);
    gfx_text(1, 12, "</>", C_HI, -1); gfx_text(5, 12, "pick a bank", C_DIM, -1);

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
