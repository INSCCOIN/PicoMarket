/* The banks: eight, each tied to a listed asset.
 *
 *   tied      a bank is either a listed finance company (BK_STOCK: it IS
 *             that stock) or a private bank whose fortunes follow a listed
 *             fund (BK_ETF). Its health is that asset's 60-day return.
 *   deposits  money stays in until you take it out, with no term and no fee,
 *             earning the bank's deposit rate: policy - 0.5%, plus its own
 *             margin, plus extra when it is weak and needs your money
 *   lines     each bank gives you a credit line at a floating rate: policy
 *             plus your grade's spread plus its margin and stress
 *   term      up to four fixed-rate loans of 1-360 months, from any bank,
 *             priced off the yield curve; paid monthly, yearly or at the end
 *   limit     all debt together <= equity x your grade's loan-to-value
 *   weak      a bank whose asset fell 45% in 60 days, or a company in a
 *             debt crisis, stops lending
 *   failure   if its stock goes bankrupt the bank fails: deposits are insured
 *             up to $250,000 and half of the rest is recovered; your debts
 *             pass to the bank that takes its place
 *   call      if equity falls below a third of all debt, the banks take free
 *             cash, then deposits, then sell your biggest longs */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "game.h"

static const char *const GRADE[8] = { "A", "AAA", "AA", "A", "BBB", "BB", "B", "CCC" };
static const float LTV[8]    = { 0.8f, 1.0f, 0.9f, 0.8f, 0.6f, 0.4f, 0.2f, 0.0f };
static const float SPREAD[8] = { 0.02f, 0.010f, 0.015f, 0.020f, 0.030f, 0.045f, 0.065f, 0.10f };

/* names for banks that are not listed themselves */
static const char *const BK_A[16] = { "First", "Harbor", "Union", "Granite", "Summit", "Pioneer", "Citizens", "Liberty",
                                      "Northern", "Coastal", "Heritage", "Keystone", "Meridian", "Beacon", "Frontier", "Atlas" };
static const char *const BK_B[4] = { "Bank", "Savings", "Trust", "Mutual" };

#define LOAN_CALL   (1.0 / 3)
#define REVIEW_DAYS 21

const char *credit_name(int g) { return GRADE[g >= 0 && g <= CR_CCC ? g : 0]; }
int credit_grade(void) { return G.credit >= CR_AAA && G.credit <= CR_CCC ? G.credit : CR_A; }

static float policy(void) { return G.m.rate > 0 ? G.m.rate : 0; }
float savings_rate(void) { float r = policy() - 0.01f; return r > 0 ? r : 0; }
static int okb(int b) { return b >= 0 && b < NBANKS; }

const char *bank_name(int b) {
    static char nm[NBANKS][32];
    if (!okb(b)) return "?";
    if (G.bk_kind[b] == BK_STOCK && G.bk_ai[b] < G.nassets) return G.a[G.bk_ai[b]].name;
    snprintf(nm[b], sizeof nm[b], "%s %s", BK_A[G.bk_nm[b] & 15], BK_B[(G.bk_nm[b] >> 4) & 3]);
    return nm[b];
}

/* ---- health and rates ---- */
float bank_health(int b) {
    if (!okb(b) || G.bk_ai[b] >= G.nassets) return 0;
    const Asset *a = &G.a[G.bk_ai[b]];
    int n = G.hist_n < 60 ? G.hist_n : 60;
    if (n < 1) return 0;
    float c = bar_close(a, (G.hist_pos - n + HIST * 2) % HIST);
    return c > 0 ? a->price / c - 1 : 0;
}
float bank_stress(int b) {
    if (!okb(b) || G.bk_ai[b] >= G.nassets) return 0;
    float s = clampf(-bank_health(b) * 0.06f, 0, 0.03f);
    if (G.bk_kind[b] == BK_STOCK && G.a[G.bk_ai[b]].distress) s += 0.02f;
    return s;
}
int bank_lending(int b) {
    if (!okb(b)) return 0;
    if (G.bk_ai[b] >= G.nassets) return 1;   /* an unlisted bank with nothing to follow */
    if (G.bk_kind[b] == BK_STOCK && G.a[G.bk_ai[b]].distress) return 0;
    return bank_health(b) > -0.45f;
}
float bank_dep_rate(int b) {
    if (!okb(b)) return 0;
    if (G.bk_dep_fix[b] > 0) return G.bk_dep_fix[b];
    float r = policy() - 0.005f + G.bk_dep_off[b] + bank_stress(b);
    return r > 0 ? r : 0;
}
float bank_line_rate(int b) {
    if (!okb(b)) return 0;
    if (G.bk_loan_fix[b] > 0) return G.bk_loan_fix[b];
    return policy() + SPREAD[credit_grade()] + G.bk_loan_off[b] + bank_stress(b) * 0.5f;
}
/* the yield curve: policy up to 3 months, the 2-year at 24, the 10-year at 120, a little more to 360 */
static float curve(int months) {
    float p = policy(), y2 = G.m.y2, y10 = G.m.y10;
    if (months <= 3) return p;
    if (months <= 24) return p + (y2 - p) * (months - 3) / 21.0f;
    if (months <= 120) return y2 + (y10 - y2) * (months - 24) / 96.0f;
    return y10 + 0.004f * (months - 120) / 240.0f;
}
float bank_term_rate(int b, int months) {
    if (!okb(b)) return 0;
    if (G.bk_loan_fix[b] > 0) return G.bk_loan_fix[b];
    return curve(months) + SPREAD[credit_grade()] + G.bk_loan_off[b] + bank_stress(b) * 0.5f;
}

/* ---- totals ---- */
double bank_deposits(void) { double v = 0; for (int b = 0; b < NBANKS; b++) v += G.bk_dep[b]; return v; }
double bank_debt_at(int b) {
    double d = okb(b) ? G.bk_line[b] : 0;
    for (int k = 0; k < MAX_TLOANS; k++) if (G.tl_amt[k] > 0 && G.tl_bank[k] == b) d += G.tl_amt[k];
    return d;
}
double bank_debt(void) {
    double d = 0;
    for (int b = 0; b < NBANKS; b++) d += G.bk_line[b];
    for (int k = 0; k < MAX_TLOANS; k++) if (G.tl_amt[k] > 0) d += G.tl_amt[k];
    return d;
}
double bank_net(void) { return bank_deposits() - bank_debt(); }
double credit_limit(void) {
    double eq = equity_of(OWNER_PLAYER);
    return eq > 0 ? eq * LTV[credit_grade()] : 0;
}
double borrow_room(void) { double r = credit_limit() - bank_debt(); return r > 0 ? r : 0; }

static void say(const char *fmt, const char *a, const char *b) { snprintf(EV.msg, sizeof EV.msg, fmt, a, b); }

/* ---- what you do ---- */
int bank_deposit(int b, double amt) {
    char m[24];
    if (!okb(b)) return 0;
    if (!(amt >= 1)) { say("Deposit at least $1%s%s", "", ""); return 0; }
    if (amt > free_cash(OWNER_PLAYER) + 0.005) { fmt_money(m, free_cash(OWNER_PLAYER)); say("Only %s free cash%s", m, ""); return 0; }
    G.acc[0].cash -= amt; G.bk_dep[b] += amt;
    journal_note("bank deposit", bank_name(b), -amt);
    return 1;
}
double bank_withdraw(int b, double amt) {
    if (!okb(b)) return 0;
    if (amt > G.bk_dep[b]) amt = G.bk_dep[b];
    if (amt <= 0) return 0;
    G.bk_dep[b] -= amt; G.acc[0].cash += amt;
    if (G.bk_dep[b] < 0.005) G.bk_dep[b] = 0;
    journal_note("bank withdrawal", bank_name(b), amt);
    return amt;
}
static int may_lend(int b, double amt) {
    char m[24];
    if (credit_grade() == CR_CCC) { say("Grade CCC: no bank will lend%s%s", "", ""); return 0; }
    if (!bank_lending(b)) { say("%.24s has stopped lending%s", bank_name(b), ""); return 0; }
    if (!(amt > 0)) return 0;
    if (amt > borrow_room() + 0.005) { fmt_money(m, borrow_room()); say("You can borrow up to %s more%s", m, ""); return 0; }
    return 1;
}
int bank_borrow(int b, double amt) {
    if (!okb(b) || !may_lend(b, amt)) return 0;
    G.bk_line[b] += amt; G.acc[0].cash += amt;
    { char d[64]; snprintf(d, sizeof d, "%s credit line at %.2f%%", bank_name(b), bank_line_rate(b) * 100);
      journal_note("borrow", d, amt); }
    return 1;
}
int bank_borrow_term(int b, double amt, int months, int pay) {
    if (!okb(b) || months < 1 || months > MAX_TERM_MONTHS || !may_lend(b, amt)) return -1;
    int k = 0;
    while (k < MAX_TLOANS && G.tl_amt[k] > 0) k++;
    if (k == MAX_TLOANS) { say("All %s term loan slots are in use%s", "4", ""); return -1; }
    G.tl_amt[k] = amt; G.tl_rate[k] = bank_term_rate(b, months); G.tl_bank[k] = (uint8_t)b;
    G.tl_start[k] = (int16_t)G.day; G.tl_days[k] = (int16_t)(months * DAYS_PER_MONTH);
    G.tl_pay[k] = (uint8_t)(pay == TP_YEAR && months < 12 ? TP_MONTH : pay);
    G.acc[0].cash += amt;
    { char d[80]; snprintf(d, sizeof d, "%s %d-month loan at %.2f%%, %s", bank_name(b), months, G.tl_rate[k] * 100,
                           G.tl_pay[k] == TP_END ? "repaid at the end" : G.tl_pay[k] == TP_YEAR ? "yearly payments" : "monthly payments");
      journal_note("term loan", d, amt); }
    return k;
}
double bank_repay(int b, double amt) {
    double fc = free_cash(OWNER_PLAYER), done = 0;
    if (amt > fc) amt = fc;
    if (amt <= 0) return 0;
    for (int i = 0; i < NBANKS && done < amt; i++) {
        if (b >= 0 && i != b) continue;
        double x = amt - done < G.bk_line[i] ? amt - done : G.bk_line[i];
        if (x > 0) { G.bk_line[i] -= x; done += x; if (G.bk_line[i] < 0.005) G.bk_line[i] = 0; }
    }
    while (done < amt - 0.005) {
        int best = -1, end = 1 << 30;
        for (int k = 0; k < MAX_TLOANS; k++)
            if (G.tl_amt[k] > 0 && (b < 0 || G.tl_bank[k] == b) && G.tl_start[k] + G.tl_days[k] < end) { end = G.tl_start[k] + G.tl_days[k]; best = k; }
        if (best < 0) break;
        double x = amt - done < G.tl_amt[best] ? amt - done : G.tl_amt[best];
        G.tl_amt[best] -= x; done += x;
        if (G.tl_amt[best] < 0.005) G.tl_amt[best] = 0;
    }
    G.acc[0].cash -= done;
    if (done > 0) journal_note("repay", b >= 0 ? bank_name(b) : "all banks", -done);
    return done;
}

/* equal payments: recomputed from the balance, so extra repayments shrink them */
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
    int n = (G.tl_days[k] - el + p - 1) / p;
    if (n <= 1) return G.tl_amt[k];
    double r = G.bank_free ? 0 : (double)G.tl_rate[k] * p / DAYS_PER_YEAR;
    return r > 0 ? G.tl_amt[k] * r / (1 - pow(1 + r, -n)) : G.tl_amt[k] / n;
}

/* ---- the banks themselves ---- */
int bank_can_tie(int ai) {
    if (ai < 0 || ai >= G.nassets) return 0;
    const Asset *a = &G.a[ai];
    if (a->delisted || a->bond || a->crypto) return 0;
    return a->etf || a->sector == SEC_FIN;
}
static int tied_elsewhere(int ai, int b) {
    for (int i = 0; i < NBANKS; i++) if (i != b && G.bk_kind[i] && G.bk_ai[i] == ai) return 1;
    return 0;
}
void bank_tie(int b, int ai) {
    if (!okb(b) || !bank_can_tie(ai)) return;
    G.bk_ai[b] = (uint16_t)ai;
    G.bk_kind[b] = G.a[ai].etf ? BK_ETF : BK_STOCK;
    G.bk_nm[b] = (uint8_t)rnd_int(64);
    G.bk_dep_off[b] = rnd_range(-0.004f, 0.006f);
    G.bk_loan_off[b] = rnd_range(-0.005f, 0.010f);
    G.bk_dep_fix[b] = G.bk_loan_fix[b] = 0;
}
/* a finance stock if one is free, else a fund: most banks are listed */
static int pick_asset(int b) {
    static uint16_t fin[MAX_ASSETS], etf[MAX_ASSETS];
    int nf = 0, ne = 0;
    for (int i = 0; i < G.nassets; i++) {
        if (!bank_can_tie(i) || tied_elsewhere(i, b)) continue;
        if (G.a[i].etf) etf[ne++] = (uint16_t)i; else fin[nf++] = (uint16_t)i;
    }
    if (nf && (!ne || rnd_f() < 0.65f)) return fin[rnd_int(nf)];
    if (ne) return etf[rnd_int(ne)];
    return -1;
}
static void bank_init(int b) {
    int ai = pick_asset(b);
    if (ai >= 0) bank_tie(b, ai);
    else {   /* no finance stock or fund in this world: an unlisted bank that follows the market */
        G.bk_ai[b] = NO_ASSET; G.bk_kind[b] = BK_ETF; G.bk_nm[b] = (uint8_t)rnd_int(64);
        G.bk_dep_off[b] = rnd_range(-0.004f, 0.006f); G.bk_loan_off[b] = rnd_range(-0.005f, 0.010f);
    }
}
void bank_setup(int fresh) {
    if (G.bk_ready && !fresh) {   /* a save from when there were fewer banks: open the rest */
        for (int b = 0; b < NBANKS; b++) if (!G.bk_kind[b]) bank_init(b);
        return;
    }
    if (fresh) {
        memset(G.bk_dep, 0, sizeof G.bk_dep); memset(G.bk_line, 0, sizeof G.bk_line); memset(G.bk_earned, 0, sizeof G.bk_earned);
    }
    G.bk_ready = 1;
    memset(G.bk_kind, 0, sizeof G.bk_kind);
    for (int b = 0; b < NBANKS; b++) bank_init(b);
    /* an older save: its term deposits and loan move to bank 1 */
    for (int k = 0; k < MAX_DEPOSITS; k++) {
        if (G.dep_amt[k] > 0) {
            int el = G.day - G.dep_start[k]; if (el < 0) el = 0; if (el > G.dep_days[k]) el = G.dep_days[k];
            G.bk_dep[0] += G.dep_amt[k] * (1 + (double)G.dep_rate[k] * el / DAYS_PER_YEAR);
        }
        G.dep_amt[k] = 0;
    }
    G.bk_line[0] += G.loan; G.loan = 0;
}

static void grade_move(int d) {
    int g = credit_grade() + d;
    if (g < CR_AAA) g = CR_AAA;
    if (g > CR_CCC) g = CR_CCC;
    if (g != credit_grade())
        add_news(NO_ASSET, d < 0 ? 1 : -1, "Your banks %s your credit to %s", d < 0 ? "upgrade" : "downgrade", credit_name(g));
    if (g != credit_grade()) {
        char t[40]; snprintf(t, sizeof t, "%s to %s", credit_name(credit_grade()), credit_name(g));
        journal_note(d < 0 ? "credit upgrade" : "credit downgrade", t, 0);
    }
    G.credit = (uint8_t)g; G.credit_clock = 0;
}

void bank_fail(int b) {
    if (!okb(b)) return;
    char nm[32], m[24];
    snprintf(nm, sizeof nm, "%s", bank_name(b));
    double dep = G.bk_dep[b], back = dep <= BANK_INSURED ? dep : BANK_INSURED + (dep - BANK_INSURED) * 0.5;
    G.bk_dep[b] = 0; G.acc[0].cash += back;
    G.acc[0].fees += dep - back;
    { char d[64]; snprintf(d, sizeof d, "%s failed: %.0f of %.0f deposit paid back", nm, back, dep);
      journal_note("bank failure", d, back); }
    /* a new bank takes its place, and your debts with it */
    int ai = pick_asset(b);
    if (ai >= 0) bank_tie(b, ai); else { G.bk_ai[b] = NO_ASSET; G.bk_kind[b] = BK_ETF; G.bk_nm[b] = (uint8_t)rnd_int(64); }
    fmt_money(m, back);
    add_news(NO_ASSET, -1, "%.22s FAILS: %s of your deposit paid back. %.20s takes over", nm, m, bank_name(b));
    snprintf(EV.msg, sizeof EV.msg, "BANK FAILURE: %.18s. You get %.14s back", nm, m);
    EV.flags |= EV_PAUSE;
    /* the rest of the finance sector feels it */
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (!a->delisted && !a->etf && a->sector == SEC_FIN) { a->mid *= 0.93f; a->price = a->mid; }
    }
}

void bank_daily(void) {
    if (!G.bk_ready) bank_setup(0);
    if (!G.credit) G.credit = CR_A;
    for (int b = 0; b < NBANKS; b++) {
        /* a bank whose own stock went bankrupt has failed */
        if (G.bk_kind[b] == BK_STOCK && (G.bk_ai[b] >= G.nassets || G.a[G.bk_ai[b]].delisted)) { bank_fail(b); continue; }
        if (G.bk_dep[b] > 0) {
            double in = G.bk_dep[b] * bank_dep_rate(b) / DAYS_PER_YEAR;
            G.bk_dep[b] += in; G.bk_earned[b] += in; G.bank_int_in += in;
            tax_income(NO_ASSET, in);
        }
        if (G.bk_line[b] > 0 && !G.bank_free) {
            double in = G.bk_line[b] * bank_line_rate(b) / DAYS_PER_YEAR;
            G.bk_line[b] += in; G.bank_int_out += in; G.acc[0].fees += in;
        }
    }
    /* term loans: fixed interest, scheduled payments, the balance due at the end */
    for (int k = 0; k < MAX_TLOANS; k++) {
        if (G.tl_amt[k] <= 0) continue;
        int b = G.tl_bank[k] < NBANKS ? G.tl_bank[k] : 0;
        double in = G.bank_free ? 0 : G.tl_amt[k] * G.tl_rate[k] / DAYS_PER_YEAR;
        G.tl_amt[k] += in; G.bank_int_out += in; G.acc[0].fees += in;
        int el = G.day + 1 - G.tl_start[k];
        if (el < G.tl_days[k]) {
            if (G.tl_pay[k] == TP_END || el % tl_period(k)) continue;
            double due = tloan_payment(k), fc = free_cash(OWNER_PLAYER);
            double pay = fc > 0 ? (fc < due ? fc : due) : 0;
            G.acc[0].cash -= pay; G.tl_amt[k] -= due;
            { char d[64]; snprintf(d, sizeof d, "%s scheduled payment%s", bank_name(b), due - pay > 0.005 ? ", part missed" : "");
              journal_note("loan payment", d, -pay); }
            if (G.tl_amt[k] < 0.005) G.tl_amt[k] = 0;
            if (due - pay > 0.005) {
                G.bk_line[b] += due - pay;
                char m[24]; fmt_money(m, due - pay);
                add_news(NO_ASSET, -1, "Missed loan payment: %s added to your credit line", m);
                grade_move(1);
            }
            continue;
        }
        double fc = free_cash(OWNER_PLAYER), pay = fc > 0 ? (fc < G.tl_amt[k] ? fc : G.tl_amt[k]) : 0;
        double rest = G.tl_amt[k] - pay;
        G.acc[0].cash -= pay; G.bk_line[b] += rest; G.tl_amt[k] = 0;
        { char d[80]; snprintf(d, sizeof d, "%s loan ended%s", bank_name(b), rest > 0.005 ? ", rest moved to the credit line" : "");
          journal_note("loan ended", d, -pay); }
        char m[24]; fmt_money(m, rest);
        if (rest > 0.005) add_news(NO_ASSET, -1, "Your %d-month loan ended: %s moved to your credit line", G.tl_days[k] / DAYS_PER_MONTH, m);
        else add_news(NO_ASSET, 0, "Your %d-month loan ended and is repaid", G.tl_days[k] / DAYS_PER_MONTH);
    }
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
    if (equity_of(OWNER_PLAYER) >= LOAN_CALL * bank_debt()) return;
    bank_call();
}

void bank_call(void) {
    G.loan_calls++;
    grade_move(2);
    /* free cash, then deposits, then the biggest longs, until debt <= equity */
    for (int guard = 0; guard < 64 && bank_debt() > 0; guard++) {
        bank_repay(-1, bank_debt());
        double eq = equity_of(OWNER_PLAYER);
        if (bank_debt() <= (eq > 0 ? eq : 0) || bank_debt() <= 0) break;
        int b = 0; while (b < NBANKS && G.bk_dep[b] <= 0) b++;
        if (b < NBANKS) { bank_withdraw(b, G.bk_dep[b]); continue; }
        if (!sell_biggest(bank_debt() - (eq > 0 ? eq : 0))) break;
    }
    char m[24]; fmt_money(m, bank_debt());
    snprintf(EV.msg, sizeof EV.msg, "LOAN MARGIN CALL: debt now %s, grade %s", m, credit_name(credit_grade()));
    EV.flags |= EV_PAUSE;
}
