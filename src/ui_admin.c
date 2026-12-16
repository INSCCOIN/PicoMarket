/* F10: the admin menu. Pick a group, then a command; fill in its values and
 * press Enter. It builds the same /command you could type and runs it. */
#include <string.h>
#include <stdio.h>
#include "ui.h"

/* an argument: "Label", "Label=default", "Label:a|b|c" (a choice, the first is
 * the default), "#Label" (the open asset's ticker), "!word" (fixed text, not shown).
 * A value left empty is left out of the command. */
typedef struct { const char *name, *desc; const char *arg[5]; } ACmd;
typedef struct { const char *name; const ACmd *c; int n; } AGroup;

static const ACmd A_MARKET[] = {
    { "crash", "Every stock falls", { "Percent=20" } },
    { "boom", "Every stock jumps", { "Percent=20" } },
    { "news", "News moves prices", { "Target:market|crypto|sector|#", "Percent=10" } },
    { "pump", "One asset jumps", { "#Ticker", "Percent=20" } },
    { "dump", "One asset drops", { "#Ticker", "Percent=20" } },
    { "price", "Set a price", { "#Ticker", "Price" } },
    { "vol", "Set its volatility", { "#Ticker", "Percent=50" } },
    { "halt", "Halt trading in it", { "#Ticker", "Hours" } },
    { "unhalt", "Trading resumes", { "#Ticker" } },
    { "phase", "Move the cycle", { "Phase:expansion|peak|contraction|trough|recovery" } },
    { "rate", "Set the policy rate", { "Percent=5" } },
    { "freeze", "Everything stands still", { 0 } },
    { "skip", "Jump ahead", { "Days=5" } },
    { "day", "Jump to a trading day", { "Day" } },
};
static const ACmd A_CORP[] = {
    { "ipo", "A new company lists", { 0 } },
    { "takeover", "A cash bid for it", { "#Ticker", "Premium %" } },
    { "split", "Split it (3 or 1:10)", { "#Ticker", "Ratio=2" } },
    { "dividend", "A special dividend", { "#Ticker", "Per share=1" } },
    { "crisis", "A debt crisis starts", { "#Ticker" } },
    { "earnings", "It reports now", { "#Ticker" } },
    { "bankrupt", "It goes bankrupt", { "#Ticker" } },
    { "rename", "Rename it", { "#Ticker", "New ticker", "Name" } },
};
static const ACmd A_YOU[] = {
    { "cash", "Add cash (- takes it)", { "Amount=10k" } },
    { "give", "Give shares (- = short)", { "#Ticker", "Quantity=100" } },
    { "clear", "Close all you hold", { 0 } },
    { "undo", "Undo your last trade", { 0 } },
    { "resetstats", "Count returns from now", { 0 } },
    { "broker", "Add an AI fund", { "!add", "Strategy" } },
    { "broker", "Set a fund's cash", { "Fund name", "!cash", "Amount=1m" } },
    { "broker", "Remove a fund", { "Fund name", "!remove" } },
};
static const ACmd A_BANK[] = {
    { "bank", "Fix a bank's rate", { "Bank:1|2|3", "!rate", "Which:dep|loan", "Percent=5" } },
    { "bank", "Rate back to market", { "Bank:1|2|3", "!rate", "Which:dep|loan", "!market" } },
    { "bank", "A bank fails now", { "Bank:1|2|3", "!fail" } },
    { "bank", "Tie it to a stock/ETF", { "Bank:1|2|3", "!tie", "#Ticker" } },
    { "banks", "Three new banks", { 0 } },
    { "loan", "Set a credit line", { "Amount=50k", "Bank:1|2|3" } },
    { "deposit", "A free deposit", { "Amount=50k", "Bank:1|2|3" } },
    { "tloan", "Add a term loan", { "Amount=100k", "Term=5y", "Pay:(at end)|monthly|yearly", "Bank:1|2|3" } },
    { "credit", "Set your grade", { "Grade:AAA|AA|A|BBB|BB|B|CCC" } },
    { "forgive", "Write debt off", { "What:all|lines|1|2|3|4" } },
    { "freeloans", "Free loans (on/off)", { 0 } },
    { "loancall", "A loan margin call now", { 0 } },
    { "bankreset", "No deposits or debt", { 0 } },
};
static const ACmd A_RATES[] = {
    { "yield", "Set a yield", { "Which:10y|2y|hy", "Percent=4" } },
    { "invert", "10Y below 2Y", { "By %=0.5" } },
    { "depeg", "A stablecoin depegs", { "Percent=-20" } },
    { "unlock", "A token unlock", { "#Coin", "Percent" } },
    { "halving", "Cut new supply", { "#Coin" } },
    { "burn", "Burn supply", { "#Coin", "Percent" } },
    { "hype", "Set a coin's hype", { "#Coin", "-1 to 1=0.5" } },
};
static const ACmd A_UTIL[] = {
    { "fair", "Fair value vs price", { "#Ticker" } },
    { "reveal", "Show fair values", { 0 } },
    { "nomargin", "Margin calls (on/off)", { 0 } },
    { "freetrade", "Fees (on/off)", { 0 } },
    { "log", "How many were used", { 0 } },
};
#define G_(a, n) { n, a, (int)(sizeof a / sizeof a[0]) }
static const AGroup AG[] = {
    G_(A_MARKET, "Market & time"), G_(A_CORP, "Companies"), G_(A_YOU, "You & funds"),
    G_(A_BANK, "Banks"), G_(A_RATES, "Rates & crypto"), G_(A_UTIL, "Utility"),
};
#define NAG (int)(sizeof AG / sizeof AG[0])

static int a_grp, a_cmd, a_field, a_focus;   /* focus: 0 groups, 1 commands, 2 values */
static char a_val[5][24];
static int a_nargs, a_arg[5], a_fresh;     /* a_fresh: the next key replaces the default */                /* visible fields -> argument slot */

static const ACmd *cur_cmd(void) { return &AG[a_grp].c[a_cmd]; }
static int nslots(const ACmd *c) { int n = 0; while (n < 5 && c->arg[n]) n++; return n; }
/* the label of an argument, without its default or choices */
static void arg_label(const char *a, char *out, int sz) {
    if (*a == '#') a++;
    int n = 0; while (a[n] && a[n] != '=' && a[n] != ':' && n < sz - 1) { out[n] = a[n]; n++; }
    out[n] = 0;
}
static const char *arg_choices(const char *a) { const char *p = strchr(a, ':'); return p ? p + 1 : NULL; }
/* the nth choice into out; returns how many there are */
static int choice(const char *ch, int idx, char *out, int sz) {
    int n = 0;
    while (*ch) {
        const char *e = strchr(ch, '|'); int l = e ? (int)(e - ch) : (int)strlen(ch);
        if (n == idx && out) { if (l > sz - 1) l = sz - 1; memcpy(out, ch, l); out[l] = 0; }
        n++; if (!e) break; ch = e + 1;
    }
    return n;
}
static const char *open_ticker(void) { return U.cur < G.nassets ? G.a[U.cur].tk : ""; }

static void load_cmd(void) {
    const ACmd *c = cur_cmd();
    a_nargs = 0; a_field = 0; a_fresh = 1;
    for (int i = 0; i < nslots(c); i++) {
        const char *a = c->arg[i];
        a_val[i][0] = 0;
        if (*a == '!') continue;
        const char *d = strchr(a, '='), *ch = arg_choices(a);
        if (ch) choice(ch, 0, a_val[i], sizeof a_val[i]);
        else if (*a == '#') snprintf(a_val[i], sizeof a_val[i], "%s", open_ticker());
        else if (d) snprintf(a_val[i], sizeof a_val[i], "%s", d + 1);
        if (ch && !strcmp(a_val[i], "#")) snprintf(a_val[i], sizeof a_val[i], "%s", open_ticker());
        a_arg[a_nargs++] = i;
    }
    if (strstr(c->arg[0] ? c->arg[0] : "", "Bank:")) snprintf(a_val[0], sizeof a_val[0], "%d", U.ksel + 1);
}
static void build(char *out, int sz) {
    const ACmd *c = cur_cmd();
    int n = snprintf(out, sz, "/%s", c->name);
    for (int i = 0; i < nslots(c) && n < sz - 1; i++) {
        const char *v = c->arg[i][0] == '!' ? c->arg[i] + 1 : a_val[i];
        if (*v && *v != '(') n += snprintf(out + n, sz - n, " %s", v);
    }
}

void admin_open(void) {
    U.screen = SCR_ADMIN;
    if (a_focus == 2) a_focus = 1;
}

void scr_admin(void) {
    gfx_rows(2, 1, C_PANEL);
    gfx_text(1, 2, "ADMIN", C_MAG, C_PANEL);
    gfx_text(8, 2, "sandbox: each one marks the game unranked", C_DIM, C_PANEL);
    /* groups on the left, the group's commands on the right */
    for (int g = 0; g < NAG; g++) {
        int on = g == a_grp, row = 4 + g;
        int bg = on ? (a_focus == 0 ? C_SEL : C_PANEL) : -1;
        gfx_textf(0, row, on ? C_HI : C_FG, bg, " %-14s", AG[g].name);
    }
    gfx_textf(0, 4 + NAG + 1, C_DIM, -1, " Used: %d", G.cheated);
    const AGroup *gp = &AG[a_grp];
    int top = a_cmd > 13 ? a_cmd - 13 : 0;
    for (int i = top; i < gp->n && i < top + 14; i++) {
        int on = i == a_cmd, row = 4 + i - top;
        int bg = on ? (a_focus == 1 ? C_SEL : C_PANEL) : -1;
        char line[40]; snprintf(line, sizeof line, "/%-9s %s", gp->c[i].name, gp->c[i].desc);
        gfx_textf(16, row, on ? C_HI : C_FG, bg, "%-37.37s", line);
        gfx_text(16, row, "/", C_MAG, bg);
    }
    /* the chosen command: its values and the line it will run */
    const ACmd *c = cur_cmd();
    gfx_rows(18, 1, C_PANEL);
    gfx_textf(1, 18, C_HI, C_PANEL, "%.50s", c->desc);
    if (!a_nargs) gfx_text(2, 19, "No values needed.", C_DIM, -1);
    for (int f = 0; f < a_nargs; f++) {
        int i = a_arg[f], on = a_focus == 2 && f == a_field, row = 19 + f;
        char lb[20]; arg_label(c->arg[i], lb, sizeof lb);
        const char *ch = arg_choices(c->arg[i]);
        gfx_textf(2, row, on ? C_HI : C_DIM, -1, "%-12.12s", lb);
        int bg = on ? C_SEL : C_PANEL;
        if (ch) gfx_textf(15, row, C_CYAN, bg, "< %-14.14s >", a_val[i]);
        else gfx_textf(15, row, C_FG, bg, " %-16.16s%s", a_val[i], on ? "_" : " ");
        if (on) gfx_text(36, row, ch ? "</> change" : "type to replace", C_DIM, -1);
    }
    char cmd[64]; build(cmd, sizeof cmd);
    gfx_textf(1, 23, C_MAG, -1, "> %.50s", cmd);
}

static void step_choice(int f, int d) {
    int i = a_arg[f];
    const char *ch = arg_choices(cur_cmd()->arg[i]);
    if (!ch) return;
    int n = choice(ch, 0, NULL, 0), at = 0;
    char t[24];
    for (int j = 0; j < n; j++) { choice(ch, j, t, sizeof t); if (!strcmp(t, a_val[i])) at = j; }
    at = (at + d + n) % n;
    choice(ch, at, a_val[i], sizeof a_val[i]);
    if (!strcmp(a_val[i], "#")) snprintf(a_val[i], sizeof a_val[i], "%s", open_ticker());
}

int key_admin(int k) {
    const AGroup *gp = &AG[a_grp];
    if (a_focus == 0) {
        if (k == K_UP) { a_grp = (a_grp + NAG - 1) % NAG; a_cmd = 0; load_cmd(); return 1; }
        if (k == K_DOWN) { a_grp = (a_grp + 1) % NAG; a_cmd = 0; load_cmd(); return 1; }
        if (k == K_RIGHT || k == K_ENTER) { a_focus = 1; load_cmd(); return 1; }
        return 0;   /* Esc, hubs and the rest work as usual */
    }
    if (a_focus == 1) {
        if (k == K_UP) { a_cmd = (a_cmd + gp->n - 1) % gp->n; load_cmd(); return 1; }
        if (k == K_DOWN) { a_cmd = (a_cmd + 1) % gp->n; load_cmd(); return 1; }
        if (k == K_LEFT || k == K_ESC || k == K_BS) { a_focus = 0; return 1; }
        if (k == K_RIGHT || k == K_ENTER) {
            if (a_nargs) { a_focus = 2; a_field = 0; a_fresh = 1; return 1; }
            char cmd[64]; build(cmd, sizeof cmd); run_command(cmd); return 1;
        }
        return 0;
    }
    /* the values: everything typed goes into them */
    int i = a_nargs ? a_arg[a_field] : 0;
    int is_ch = a_nargs && arg_choices(cur_cmd()->arg[i]) != NULL;
    if (k == K_ESC) { a_focus = 1; return 1; }
    if (k == K_UP) { if (a_field > 0) a_field--; a_fresh = 1; return 1; }
    if (k == K_DOWN || k == K_TAB) { if (a_field < a_nargs - 1) a_field++; a_fresh = 1; return 1; }
    if (k == K_ENTER) { char cmd[64]; build(cmd, sizeof cmd); run_command(cmd); return 1; }
    if (is_ch && (k == K_LEFT || k == K_RIGHT || k == ' ')) { step_choice(a_field, k == K_LEFT ? -1 : 1); return 1; }
    if (k == K_LEFT && !is_ch) { a_focus = 1; return 1; }
    if (!a_nargs) return 1;
    if (k == K_BS || k == K_DEL) { a_fresh = 0; int l = (int)strlen(a_val[i]); if (l) a_val[i][l - 1] = 0; else if (k == K_BS) a_focus = 1; return 1; }
    if (k >= 32 && k < 127 && !is_ch) {
        if (a_fresh) { a_val[i][0] = 0; a_fresh = 0; }
        int l = (int)strlen(a_val[i]);
        if (l < (int)sizeof a_val[i] - 1 && k != ' ') { a_val[i][l] = (char)k; a_val[i][l + 1] = 0; }
        return 1;
    }
    return 1;   /* keep hub keys and the rest from firing while typing */
}
