/* The bank: the player's savings rate, term deposits, a loan against the
 * account and a credit grade that prices the loan.
 *
 *   savings   free cash earns the policy rate less 1% (paid in sim.c)
 *   deposits  1, 3 or 12 months at a rate fixed when opened; breaking one
 *             early gives back the money less 1%, with no interest
 *   loan      drawn into cash, interest added daily at the policy rate plus
 *             a spread set by the grade; the most you can owe is your
 *             equity times the grade's loan-to-value (AAA 100% = 2x)
 *   grade     AAA..CCC; reviewed every 21 trading days from your leverage;
 *             a loan margin call costs two notches
 *   call      if equity falls below a third of the loan, the bank takes
 *             free cash, then breaks deposits, then sells your biggest
 *             longs until the loan is no more than your equity */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "game.h"

static const char *const GRADE[8] = { "A", "AAA", "AA", "A", "BBB", "BB", "B", "CCC" };
static const float LTV[8]    = { 0.8f, 1.0f, 0.9f, 0.8f, 0.6f, 0.4f, 0.2f, 0.0f };
static const float SPREAD[8] = { 0.02f, 0.010f, 0.015f, 0.020f, 0.030f, 0.045f, 0.065f, 0.10f };

#define BREAK_FEE   0.01     /* of the principal, for breaking a deposit early */
#define LOAN_CALL   (1.0 / 3) /* equity below this share of the loan: margin call */
#define REVIEW_DAYS 21

const char *credit_name(int g) { return GRADE[g >= 0 && g <= CR_CCC ? g : 0]; }
int credit_grade(void) { return G.credit >= CR_AAA && G.credit <= CR_CCC ? G.credit : CR_A; }

static float policy(void) { return G.m.rate > 0 ? G.m.rate : 0; }
float savings_rate(void) { float r = policy() - 0.01f; return r > 0 ? r : 0; }
float term_rate(int days) {
    float r = days >= DAYS_PER_YEAR ? 0.5f * (policy() + G.m.y2) + 0.0025f   /* a year follows the 2-year yield */
            : days >= 63 ? policy() - 0.003f : policy() - 0.006f;
    return r > 0 ? r : 0;
}
float loan_rate(void) { return policy() + SPREAD[credit_grade()]; }

double deposit_value(int k) {
    if (k < 0 || k >= MAX_DEPOSITS || G.dep_amt[k] <= 0) return 0;
    int el = G.day - G.dep_start[k];
    if (el < 0) el = 0;
    if (el > G.dep_days[k]) el = G.dep_days[k];
    return G.dep_amt[k] * (1 + (double)G.dep_rate[k] * el / DAYS_PER_YEAR);
}
double deposits_total(void) {
    double v = 0;
    for (int k = 0; k < MAX_DEPOSITS; k++) v += deposit_value(k);
    return v;
}
double bank_net(void) { return deposits_total() - G.loan; }

double credit_limit(void) {
    double eq = equity_of(OWNER_PLAYER);
    return eq > 0 ? eq * LTV[credit_grade()] : 0;
}
double borrow_room(void) {
    double r = credit_limit() - G.loan;
    return r > 0 ? r : 0;
}

static void say(const char *fmt, const char *a, const char *b) {
    snprintf(EV.msg, sizeof EV.msg, fmt, a, b);
}

int bank_deposit(double amt, int days) {
    char m[24], t[16];
    if (!(amt >= 1)) { say("Deposit at least $1%s%s", "", ""); return -1; }
    if (amt > free_cash(OWNER_PLAYER)) { fmt_money(m, free_cash(OWNER_PLAYER)); say("Only %s free cash%s", m, ""); return -1; }
    int k = 0;
    while (k < MAX_DEPOSITS && G.dep_amt[k] > 0) k++;
    if (k == MAX_DEPOSITS) { say("All %s deposit slots are in use%s", "6", ""); return -1; }
    G.acc[0].cash -= amt;
    G.dep_amt[k] = amt; G.dep_rate[k] = term_rate(days);
    G.dep_start[k] = (int16_t)G.day; G.dep_days[k] = (int16_t)days;
    fmt_money(m, amt); snprintf(t, sizeof t, "%.2f%%", G.dep_rate[k] * 100);
    say("Deposited %s at %s", m, t);
    return k;
}

int bank_break(int k) {
    if (k < 0 || k >= MAX_DEPOSITS || G.dep_amt[k] <= 0) return 0;
    double back = G.dep_amt[k] * (1 - BREAK_FEE);
    G.acc[0].cash += back;
    G.acc[0].fees += G.dep_amt[k] - back;
    G.dep_amt[k] = 0;
    return 1;
}

int bank_borrow(double amt) {
    char m[24];
    if (credit_grade() == CR_CCC) { say("Grade CCC: the bank won't lend%s%s", "", ""); return 0; }
    if (!(amt > 0)) return 0;
    if (amt > borrow_room() + 0.005) { fmt_money(m, borrow_room()); say("You can borrow up to %s more%s", m, ""); return 0; }
    G.loan += amt;
    G.acc[0].cash += amt;
    return 1;
}

double bank_repay(double amt) {
    double fc = free_cash(OWNER_PLAYER);
    if (amt > G.loan) amt = G.loan;
    if (amt > fc) amt = fc;
    if (amt <= 0) return 0;
    G.loan -= amt; G.acc[0].cash -= amt;
    if (G.loan < 0.005) G.loan = 0;
    return amt;
}

static void grade_move(int d) {
    int g = credit_grade() + d;
    if (g < CR_AAA) g = CR_AAA;
    if (g > CR_CCC) g = CR_CCC;
    if (g != credit_grade()) {
        add_news(255, d < 0 ? 1 : -1, "Your bank %s your credit to %s", d < 0 ? "upgrades" : "downgrades", credit_name(g));
    }
    G.credit = (uint8_t)g; G.credit_clock = 0;
}

void bank_daily(void) {
    if (!G.credit) G.credit = CR_A;
    /* the loan grows by a day's interest */
    if (G.loan > 0) {
        double in = G.loan * loan_rate() / DAYS_PER_YEAR;
        G.loan += in; G.bank_int_out += in; G.acc[0].fees += in;
    }
    /* deposits that mature today pay out */
    for (int k = 0; k < MAX_DEPOSITS; k++) {
        if (G.dep_amt[k] <= 0 || G.day + 1 - G.dep_start[k] < G.dep_days[k]) continue;
        double v = G.dep_amt[k] * (1 + (double)G.dep_rate[k] * G.dep_days[k] / DAYS_PER_YEAR);
        double in = v - G.dep_amt[k];
        G.acc[0].cash += v; G.bank_int_in += in;
        tax_income(255, in);
        char m[24]; fmt_money(m, v);
        add_news(255, 1, "Your %d-month deposit matured: %s paid to cash", G.dep_days[k] / 21, m);
        G.dep_amt[k] = 0;
    }
    /* the grade: reviewed every 21 days from leverage; broke = CCC */
    double eq = equity_of(OWNER_PLAYER);
    if (eq <= 0) { if (credit_grade() != CR_CCC) grade_move(CR_CCC - credit_grade()); return; }
    if (++G.credit_clock < REVIEW_DAYS) return;
    double lev = G.loan / eq;
    if (lev < 0.3) grade_move(-1);
    else if (lev > 0.8) grade_move(1);
    else G.credit_clock = 0;
}

/* sell part of the biggest long to raise `need` in cash */
static int sell_biggest(double need) {
    int best = -1; double bv = 0;
    for (int i = 0; i < G.nassets; i++) {
        double v = G.ppos[i] > 0 ? G.ppos[i] * G.a[i].price : 0;
        if (v > bv && !G.a[i].halted && !G.a[i].delisted) { bv = v; best = i; }
    }
    if (best < 0) return 0;
    float q = (float)G.ppos[best];
    if (bv > need * 1.05) q = (float)(need * 1.05 / G.a[best].price);
    float avg;
    cancel_matching(OWNER_PLAYER, best);
    float f = execute(OWNER_PLAYER, best, SIDE_SELL, q, 0, &avg);
    if (f > 0) add_news(best, -1, "Loan margin call: the bank sold your %s", G.a[best].tk);
    return f > 0;
}

void bank_check(void) {
    if (G.loan <= 0 || G.nomargin) return;
    double eq = equity_of(OWNER_PLAYER);
    if (eq >= LOAN_CALL * G.loan) return;
    G.loan_calls++;
    grade_move(2);
    /* free cash first, then deposits, then the biggest longs, until loan <= equity */
    for (int guard = 0; guard < 64 && G.loan > 0; guard++) {
        bank_repay(G.loan);
        eq = equity_of(OWNER_PLAYER);
        if (G.loan <= (eq > 0 ? eq : 0) || G.loan <= 0) break;
        int k = 0; while (k < MAX_DEPOSITS && G.dep_amt[k] <= 0) k++;
        if (k < MAX_DEPOSITS) { bank_break(k); continue; }
        if (!sell_biggest(G.loan - (eq > 0 ? eq : 0))) break;
    }
    char m[24]; fmt_money(m, G.loan);
    snprintf(EV.msg, sizeof EV.msg, "LOAN MARGIN CALL: loan now %s, grade %s", m, credit_name(credit_grade()));
    EV.flags |= EV_PAUSE;
}
