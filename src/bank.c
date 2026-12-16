/* The bank: the player's savings rate, term deposits, a loan against the
 * account and a credit grade that prices the loan.
 *
 *   savings   free cash earns the policy rate less 1% (paid in sim.c)
 *   deposits  1 to 360 months at a rate fixed when opened, from the yield
 *             curve; breaking one early gives back the money less 1%, with
 *             no interest
 *   loans     a credit line (floating: policy rate plus a spread set by the
 *             grade) and up to four fixed-rate term loans of 1 to 360 months
 *             (the curve for that term plus the spread). Interest is added
 *             daily; a term loan's balance is due when it ends, and what cash
 *             can't cover moves onto the credit line. All debt together may
 *             be at most your equity times the grade's loan-to-value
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
/* the yield curve for a term: policy rate up to 3 months, the 2-year yield at
 * 24, the 10-year at 120, then a little more out to 30 years */
static float curve(int months) {
    float p = policy(), y2 = G.m.y2, y10 = G.m.y10;
    if (months <= 3) return p;
    if (months <= 24) return p + (y2 - p) * (months - 3) / 21.0f;
    if (months <= 120) return y2 + (y10 - y2) * (months - 24) / 96.0f;
    return y10 + 0.004f * (months - 120) / 240.0f;
}
float term_rate(int days) {
    int m = days / DAYS_PER_MONTH;
    float r = curve(m < 1 ? 1 : m) - 0.005f;
    return r > 0 ? r : 0;
}
float tloan_rate(int months) { return curve(months) + SPREAD[credit_grade()]; }
float loan_rate(void) { return policy() + SPREAD[credit_grade()]; }
double bank_debt(void) {
    double d = G.loan;
    for (int k = 0; k < MAX_TLOANS; k++) d += G.tl_amt[k] > 0 ? G.tl_amt[k] : 0;
    return d;
}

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
double bank_net(void) { return deposits_total() - bank_debt(); }

double credit_limit(void) {
    double eq = equity_of(OWNER_PLAYER);
    return eq > 0 ? eq * LTV[credit_grade()] : 0;
}
double borrow_room(void) {
    double r = credit_limit() - bank_debt();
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

int bank_borrow_term(double amt, int months, int pay) {
    char m[24];
    if (credit_grade() == CR_CCC) { say("Grade CCC: the bank won't lend%s%s", "", ""); return -1; }
    if (!(amt > 0) || months < 1 || months > MAX_TERM_MONTHS) return -1;
    if (amt > borrow_room() + 0.005) { fmt_money(m, borrow_room()); say("You can borrow up to %s more%s", m, ""); return -1; }
    int k = 0;
    while (k < MAX_TLOANS && G.tl_amt[k] > 0) k++;
    if (k == MAX_TLOANS) { say("All %s term loan slots are in use%s", "4", ""); return -1; }
    G.tl_amt[k] = amt; G.tl_rate[k] = tloan_rate(months);
    G.tl_start[k] = (int16_t)G.day; G.tl_days[k] = (int16_t)(months * DAYS_PER_MONTH);
    G.tl_pay[k] = (uint8_t)(pay == TP_YEAR && months < 12 ? TP_MONTH : pay);
    G.acc[0].cash += amt;
    return k;
}

static void grade_move(int d);
/* equal payments: each pays the interest and enough principal that the loan
 * ends at zero; recomputed from the balance, so extra repayments shrink them */
static int tl_period(int k) { return G.tl_pay[k] == TP_YEAR ? DAYS_PER_YEAR : DAYS_PER_MONTH; }
int tloan_next_due(int k) {
    if (G.tl_amt[k] <= 0) return 0;
    int el = G.day - G.tl_start[k], left = G.tl_days[k] - el;
    if (G.tl_pay[k] == TP_END) return left;
    int p = tl_period(k), d = p - el % p;
    return d < left ? d : left;
}
double tloan_payment(int k) {
    if (G.tl_amt[k] <= 0 || G.tl_pay[k] == TP_END) return 0;
    int p = tl_period(k), el = G.day - G.tl_start[k];
    int n = (G.tl_days[k] - el + p - 1) / p;          /* payments left, this one included */
    if (n <= 1) return G.tl_amt[k];
    double r = G.bank_free ? 0 : (double)G.tl_rate[k] * p / DAYS_PER_YEAR;
    return r > 0 ? G.tl_amt[k] * r / (1 - pow(1 + r, -n)) : G.tl_amt[k] / n;
}

/* the credit line first, then the term loans that end soonest; no fee */
double bank_repay(double amt) {
    double fc = free_cash(OWNER_PLAYER), done = 0;
    if (amt > fc) amt = fc;
    if (amt <= 0) return 0;
    double x = amt < G.loan ? amt : G.loan;
    if (x > 0) { G.loan -= x; done += x; if (G.loan < 0.005) G.loan = 0; }
    while (done < amt - 0.005) {
        int best = -1, end = 1 << 30;
        for (int k = 0; k < MAX_TLOANS; k++)
            if (G.tl_amt[k] > 0 && G.tl_start[k] + G.tl_days[k] < end) { end = G.tl_start[k] + G.tl_days[k]; best = k; }
        if (best < 0) break;
        x = amt - done < G.tl_amt[best] ? amt - done : G.tl_amt[best];
        G.tl_amt[best] -= x; done += x;
        if (G.tl_amt[best] < 0.005) G.tl_amt[best] = 0;
    }
    G.acc[0].cash -= done;
    return done;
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

void bank_mature(int k) {
    if (k < 0 || k >= MAX_DEPOSITS || G.dep_amt[k] <= 0) return;
    double v = G.dep_amt[k] * (1 + (double)G.dep_rate[k] * G.dep_days[k] / DAYS_PER_YEAR);
    double in = v - G.dep_amt[k];
    G.acc[0].cash += v; G.bank_int_in += in;
    tax_income(255, in);
    char m[24]; fmt_money(m, v);
    add_news(255, 1, "Your %d-month deposit matured: %s paid to cash", G.dep_days[k] / DAYS_PER_MONTH, m);
    G.dep_amt[k] = 0;
}

void bank_daily(void) {
    if (!G.credit) G.credit = CR_A;
    /* the loan grows by a day's interest */
    if (G.loan > 0) {
        double in = G.bank_free ? 0 : G.loan * loan_rate() / DAYS_PER_YEAR;
        G.loan += in; G.bank_int_out += in; G.acc[0].fees += in;
    }
    /* term loans grow by their fixed rate; at the end the balance is due */
    for (int k = 0; k < MAX_TLOANS; k++) {
        if (G.tl_amt[k] <= 0) continue;
        double in = G.bank_free ? 0 : G.tl_amt[k] * G.tl_rate[k] / DAYS_PER_YEAR;
        G.tl_amt[k] += in; G.bank_int_out += in; G.acc[0].fees += in;
        int el = G.day + 1 - G.tl_start[k];
        if (el < G.tl_days[k]) {
            if (G.tl_pay[k] == TP_END || el % tl_period(k)) continue;
            /* a scheduled payment: from free cash; what is missing goes on the credit line */
            double due = tloan_payment(k), fc = free_cash(OWNER_PLAYER);
            double pay = fc > 0 ? (fc < due ? fc : due) : 0;
            G.acc[0].cash -= pay; G.tl_amt[k] -= due;
            if (G.tl_amt[k] < 0.005) G.tl_amt[k] = 0;
            if (due - pay > 0.005) {
                G.loan += due - pay;
                char m[24]; fmt_money(m, due - pay);
                add_news(255, -1, "Missed loan payment: %s added to your credit line", m);
                grade_move(1);
            }
            continue;
        }
        double fc = free_cash(OWNER_PLAYER), pay = fc > 0 ? (fc < G.tl_amt[k] ? fc : G.tl_amt[k]) : 0;
        double rest = G.tl_amt[k] - pay;
        G.acc[0].cash -= pay; G.loan += rest; G.tl_amt[k] = 0;
        char m[24]; fmt_money(m, rest);
        if (rest > 0.005) add_news(255, -1, "Your %d-month loan ended: %s moved to your credit line", G.tl_days[k] / DAYS_PER_MONTH, m);
        else add_news(255, 0, "Your %d-month loan ended and is repaid", G.tl_days[k] / DAYS_PER_MONTH);
    }
    /* deposits that mature today pay out */
    for (int k = 0; k < MAX_DEPOSITS; k++)
        if (G.dep_amt[k] > 0 && G.day + 1 - G.dep_start[k] >= G.dep_days[k]) bank_mature(k);
    /* the grade: reviewed every 21 days from leverage; broke = CCC */
    double eq = equity_of(OWNER_PLAYER);
    if (eq <= 0) { if (credit_grade() != CR_CCC) grade_move(CR_CCC - credit_grade()); return; }
    if (++G.credit_clock < REVIEW_DAYS) return;
    double lev = bank_debt() / eq;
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
    if (bank_debt() <= 0 || G.nomargin) return;
    double eq = equity_of(OWNER_PLAYER);
    if (eq >= LOAN_CALL * bank_debt()) return;
    bank_call();
}

/* the call itself: also what admin loancall runs */
void bank_call(void) {
    double eq;
    G.loan_calls++;
    grade_move(2);
    /* free cash first, then deposits, then the biggest longs, until debt <= equity */
    for (int guard = 0; guard < 64 && bank_debt() > 0; guard++) {
        bank_repay(bank_debt());
        eq = equity_of(OWNER_PLAYER);
        if (bank_debt() <= (eq > 0 ? eq : 0) || bank_debt() <= 0) break;
        int k = 0; while (k < MAX_DEPOSITS && G.dep_amt[k] <= 0) k++;
        if (k < MAX_DEPOSITS) { bank_break(k); continue; }
        if (!sell_biggest(bank_debt() - (eq > 0 ? eq : 0))) break;
    }
    char m[24]; fmt_money(m, bank_debt());
    snprintf(EV.msg, sizeof EV.msg, "LOAN MARGIN CALL: debt now %s, grade %s", m, credit_name(credit_grade()));
    EV.flags |= EV_PAUSE;
}
