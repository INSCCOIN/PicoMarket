/* Two menus on one screen:
 *   F10, the admin menu: sandbox commands, run as /command.
 *   F12, Actions: everything you could type on the command line, as menus.
 * Pick a group, then a command; set its values and press Enter (or Run). It
 * builds the same command you could type and runs it. Every value can be set
 * with Left/Right or by clicking < >, so no typing is needed; typing a value
 * still works from a keyboard. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "ui.h"

/* an argument:
 *   "Label=default"   a number: Left/Right step 1, 2, 5, 10, 20, 50 ...
 *   "Label~all=10k"   the same, with "all" (or another word) past the top
 *   "Label:a|b|c"     a choice, the first is the default; "#" = the open asset
 *   "#Ticker"         an asset: Left/Right go through them ("#Coin": coins)
 *   "^Fund"           an AI fund: Left/Right go through them
 *   "Label"           a number with no default (Price: the asset's price)
 *   "!word"           fixed text, not shown
 * A value left empty, or "(...)", is left out of the command. */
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
static const AGroup ADMIN_G[] = {
    G_(A_MARKET, "Market"), G_(A_CORP, "Company"), G_(A_YOU, "You"),
    G_(A_BANK, "Banks"), G_(A_RATES, "Rates"), G_(A_UTIL, "Utility"),
};
#define NAG_ADMIN (int)(sizeof ADMIN_G / sizeof ADMIN_G[0])

#define BANKS ":1|2|3|4|5|6|7|8"
static const ACmd P_TRADE[] = {
    { "buy", "Buy at market", { "#Ticker", "Qty=100" } },
    { "buy", "Buy at a limit price", { "#Ticker", "Qty=100", "!@", "Price" } },
    { "sell", "Sell at market", { "#Ticker", "Qty~all=100" } },
    { "sell", "Sell at a limit price", { "#Ticker", "Qty~all=100", "!@", "Price" } },
    { "buy", "Buy with a dollar amount", { "#Ticker", "Dollars=$1k" } },
    { "short", "Sell short", { "#Ticker", "Qty=100" } },
    { "cover", "Buy back a short", { "#Ticker", "Qty~all=100" } },
    { "close", "Close a position", { "What:#|all" } },
    { "cancel", "Cancel every open order", { "!all" } },
    { "alert", "Alert at a price", { "#Ticker", "When:>|<", "Price" } },
    { "watch", "Watchlist on/off", { "#Ticker" } },
    { "goto", "Open an asset", { "#Ticker" } },
};
static const ACmd P_BANK[] = {
    { "deposit", "Save in a bank", { "Amount~all=10k", "Bank" BANKS } },
    { "withdraw", "Take savings out", { "Amount~all=10k", "Bank" BANKS } },
    { "borrow", "Borrow on a credit line", { "Amount~max=10k", "Bank:@1|@2|@3|@4|@5|@6|@7|@8" } },
    { "borrow", "A fixed-rate term loan", { "Amount~max=10k", "Term:1y|3m|6m|2y|3y|5y|7y|10y|15y|20y|30y",
                                             "Pay:(at end)|monthly|yearly", "Bank:@1|@2|@3|@4|@5|@6|@7|@8" } },
    { "repay", "Pay debt down", { "Amount~all=10k", "Bank:(any)|@1|@2|@3|@4|@5|@6|@7|@8" } },
    { "bank", "Open a bank", { "Bank" BANKS } },
};
static const ACmd P_GAME[] = {
    { "save", "Save the game", { "Slot:1|2|3|4|5|6|7|8" } },
    { "load", "Load a save", { "Slot:1|2|3|4|5|6|7|8" } },
    { "speed", "Clock speed", { "Speed:x1|x2|x3|x5|x10|x20|x50|x100" } },
    { "step", "Jump ahead (paused)", { "By:1d|6h|2d|1w" } },
    { "new", "A new world", { "Seed=1" } },
    { "tour", "The tour on/off", { 0 } },
    { "help", "Help pages", { 0 } },
};
static const ACmd P_GO[] = {
    { "heat", "The heatmap", { 0 } },
    { "fut", "Futures & currencies", { 0 } },
    { "review", "Your trade review", { 0 } },
    { "goal", "Scenario goal", { 0 } },
};
static const AGroup PG[] = {
    G_(P_TRADE, "Trade"), G_(P_BANK, "Bank"), G_(P_GAME, "Game"), G_(P_GO, "Go to"),
};
#define NPG (int)(sizeof PG / sizeof PG[0])

static int a_player, a_back;
static void step_choice(int f, int d);                     /* Actions (not admin); the screen to go back to */
#define AG (a_player ? PG : ADMIN_G)
#define NAG (a_player ? NPG : NAG_ADMIN)

static int a_grp, a_cmd, a_field, a_focus = 1;   /* focus: 1 commands, 2 values */
static char a_val[5][24];
static int a_nargs, a_arg[5], a_fresh;     /* a_fresh: the next key replaces the default */                /* visible fields -> argument slot */

static const ACmd *cur_cmd(void) { return &AG[a_grp].c[a_cmd]; }
static int nslots(const ACmd *c) { int n = 0; while (n < 5 && c->arg[n]) n++; return n; }
/* the label of an argument, without its default or choices */
static void arg_label(const char *a, char *out, int sz) {
    if (*a == '#') a++;
    int n = 0; while (a[n] && a[n] != '=' && a[n] != ':' && a[n] != '~' && n < sz - 1) { out[n] = a[n]; n++; }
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
/* a number as a command takes it: 12500 -> 12.5k, 0.25 -> 0.25 */
static void fmt_plain(char *o, int sz, double v) {
    static const struct { double m; const char *s; } S[] = { { 1e12, "t" }, { 1e9, "b" }, { 1e6, "m" }, { 1e3, "k" } };
    double a = fabs(v);
    for (int i = 0; i < 4; i++)
        if (a >= S[i].m && fmod(a, S[i].m / 100) < 1e-9 * a) { snprintf(o, sz, "%g%s", v / S[i].m, S[i].s); return; }
    if (a >= 100 || a == floor(a)) snprintf(o, sz, "%.0f", v);
    else snprintf(o, sz, "%.4g", v);
}
/* the next number on a 1-2-5 ladder (..., 0.1, 0.2, 0.5, 1, 2, 5, 10, ...), through 0 to negatives */
double ladder(double v, int d) {
    if (v == 0) return d > 0 ? 1 : -1;
    if (v < 0) return -ladder(-v, -d);
    double e = pow(10, floor(log10(v) + 1e-9)), m = v / e;
    static const double L[] = { 1, 2, 5 };
    int i = 0; double best = 1e300;
    for (int j = 0; j < 3; j++) if (fabs(L[j] - m) < best) { best = fabs(L[j] - m); i = j; }
    double on = L[i] * e;
    if (fabs(on - v) > 1e-9 * v && (d > 0) == (on > v)) return on;   /* between steps: to the nearer one first */
    i += d;
    if (i > 2) { i = 0; e *= 10; }
    if (i < 0) { i = 2; e /= 10; }
    double r = L[i] * e;
    return r < 0.01 ? 0 : r;
}
/* an AI fund, by the first word of its name: d = 0 the first, +-1 the next */
static void fund_step(char *v, int sz, int d) {
    int n = 0, at = -1, ids[MAX_BROKERS + 1];
    for (int w = 1; w <= G.nbrokers; w++) if (G.acc[w].active) {
        char f[24]; int l = 0; while (G.acc[w].name[l] && G.acc[w].name[l] != ' ' && l < 23) { f[l] = G.acc[w].name[l]; l++; } f[l] = 0;
        if (!strcmp(f, v)) at = n;
        ids[n++] = w;
    }
    if (!n) { v[0] = 0; return; }
    at = at < 0 ? 0 : (at + d + n) % n;
    const char *nm = G.acc[ids[at]].name; int l = 0;
    while (nm[l] && nm[l] != ' ' && l < sz - 1) { v[l] = nm[l]; l++; }
    v[l] = 0;
}
/* an asset: the next one in the list (coins only for #Coin) */
static void asset_step(char *v, int sz, int d, int coins) {
    int at = find_asset(v), n = G.nassets;
    if (at < 0) at = U.cur < n ? U.cur : 0;
    for (int t = 0; t < n; t++) {
        at = (at + d + n) % n;
        const Asset *a = &G.a[at];
        if (!a->delisted && !asset_hidden(a) && (!coins || a->crypto)) break;
    }
    snprintf(v, sz, "%s", G.a[at].tk);
}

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
    for (int i = 0; i < nslots(c); i++) {
        const char *a = c->arg[i];
        if (!strncmp(a, "Bank:", 5) && !a_player) snprintf(a_val[i], sizeof a_val[i], "%d", U.ksel + 1);
        if (!strncmp(a, "Bank:1", 6) || !strncmp(a, "Bank:@1", 7)) snprintf(a_val[i], sizeof a_val[i], "%s%d", a[5] == '@' ? "@" : "", U.ksel + 1);
        if (!strcmp(a, "Price") && U.cur < G.nassets) fmt_plain(a_val[i], sizeof a_val[i], G.a[U.cur].price);
        if (*a == '^') fund_step(a_val[i], sizeof a_val[i], 0);
    }
}
static void build(char *out, int sz) {
    const ACmd *c = cur_cmd();
    int n = snprintf(out, sz, "%s%s", a_player ? "" : "/", c->name);
    for (int i = 0; i < nslots(c) && n < sz - 1; i++) {
        const char *v = c->arg[i][0] == '!' ? c->arg[i] + 1 : a_val[i];
        if (*v && *v != '(') n += snprintf(out + n, sz - n, " %s", v);
    }
}

static int a_grp_saved[2], a_cmd_saved[2];
static void menu_open(int player) {
    if (U.screen != SCR_ADMIN) a_back = U.screen;
    a_grp_saved[a_player] = a_grp; a_cmd_saved[a_player] = a_cmd;
    a_player = player;
    a_grp = a_grp_saved[player]; a_cmd = a_cmd_saved[player];
    if (a_grp >= NAG) a_grp = 0;
    if (a_cmd >= AG[a_grp].n) a_cmd = 0;
    U.screen = SCR_ADMIN;
    a_focus = 1;
    load_cmd();
}
void admin_open(void) { menu_open(0); }
int  menu_is_actions(void) { return a_player; }
/* Actions, at a command (its name and words of its description), values ready */
void actions_open(const char *verb, const char *desc) {
    menu_open(1);
    if (!verb) return;
    for (int g = 0; g < NPG; g++) for (int i = 0; i < PG[g].n; i++)
        if (!strcmp(PG[g].c[i].name, verb) && (!desc || strstr(PG[g].c[i].desc, desc))) {
            a_grp = g; a_cmd = i; load_cmd();
            if (a_nargs) { a_focus = 2; a_field = 0; a_fresh = 1; }
            return;
        }
}
static void menu_close(void) { U.screen = a_player ? a_back : SCR_MARKET; }

/* clicks */
static void hit_group(int g) { a_grp = g; a_cmd = 0; a_focus = 1; load_cmd(); }
static void hit_cmd(int i) {
    if (i == a_cmd && a_focus == 1) { key_admin(K_ENTER); return; }
    a_cmd = i; a_focus = 1; load_cmd();
}
static void hit_field(int f) { a_focus = 2; a_field = f; a_fresh = 1; }

/* Left/Right on a value: choices, assets and funds cycle; numbers step 1-2-5 */
static int steppable(const char *a) {
    if (arg_choices(a) || *a == '#' || *a == '^') return 1;
    return strchr(a, '=') != NULL || !strcmp(a, "Price");
}
static void value_step(int f, int d) {
    int i = a_arg[f];
    const char *a = cur_cmd()->arg[i];
    char *v = a_val[i]; int sz = sizeof a_val[i];
    a_fresh = 1;
    if (arg_choices(a)) { step_choice(f, d); return; }
    if (*a == '#') { asset_step(v, sz, d, !strncmp(a, "#Coin", 5)); return; }
    if (*a == '^') { fund_step(v, sz, d); return; }
    if (!steppable(a)) return;
    /* "Qty~all=100": past the top of the ladder is the word */
    const char *w = strchr(a, '~'); char word[8] = "";
    if (w) { int l = 0; w++; while (w[l] && w[l] != '=' && l < 7) { word[l] = w[l]; l++; } word[l] = 0; }
    if (word[0] && !strcmp(v, word)) { if (d < 0) snprintf(v, sz, "1m"); return; }
    int dollar = v[0] == '$';
    double x = 0;
    if (!money_arg(v, &x)) x = 0;
    if (!strcmp(a, "Price")) {                    /* a price: 1% steps from where it is */
        if (x <= 0 && U.cur < G.nassets) x = G.a[U.cur].price;
        x *= d > 0 ? 1.01 : 1 / 1.01;
        snprintf(v, sz, x >= 100 ? "%.2f" : x >= 1 ? "%.3f" : "%.6f", x);
        return;
    }
    x = ladder(x, d);
    if (word[0] && x >= 1e15) { snprintf(v, sz, "%s", word); return; }
    if (word[0] && x < 0) x = 0;
    char t[24]; fmt_plain(t, sizeof t, x);
    snprintf(v, sz, "%s%s", dollar ? "$" : "", t);
}
static void arrow_click(int id) { hit_field(id >> 1); value_step(id >> 1, (id & 1) ? 1 : -1); }
static void arrow(int col, int row, int f, int d) {
    int y = ROWY(row), hov = ui_mx >= col * CW && ui_mx < (col + 2) * CW && ui_my >= y && ui_my < y + CH;
    gfx_round(col * CW, y + 1, 2 * CW - 1, CH - 2, hov ? C_SEL : C_DARK);
    gfx_char_px(col * CW + CW / 2, y, d < 0 ? '<' : '>', C_CYAN, -1);
    if (hov) ui_hover(col * CW, y, 2 * CW, CH);
    ui_hit(col, row, 2, f * 2 + (d > 0), arrow_click);
}
static void run_it(void) {
    char cmd[64]; build(cmd, sizeof cmd);
    run_command(cmd);
    if (a_player && U.screen == SCR_ADMIN) menu_close();   /* done: back where you were */
}
static void hit_run(int id) { (void)id; run_it(); }
static void hit_back(int id) { (void)id; if (a_focus == 2) a_focus = 1; else menu_close(); }

void scr_admin(void) {
    /* title, with the keys right there (the footer can be covered) */
    gfx_rows(2, 1, C_PANEL);
    int acc = a_player ? C_HI : C_MAG;
    if (a_player) {
        gfx_text(1, 2, "ACTIONS", C_HI, C_PANEL);
        gfx_text(9, 2, "everything the command line does, as menus", C_DIM, C_PANEL);
    } else {
        gfx_text(1, 2, "ADMIN", C_MAG, C_PANEL);
        gfx_text(7, 2, "sandbox: marks the game unranked", C_DIM, C_PANEL);
        gfx_textf(COLS - 9, 2, C_DIM, C_PANEL, "used %3d", G.cheated);
    }
    /* the groups as tabs: Left/Right */
    int x = 1;
    for (int g = 0; g < NAG; g++) {
        int on = g == a_grp, len = (int)strlen(AG[g].name);
        if (on) { gfx_round(x * CW - 2, ROWY(3), (len + 1) * CW, CH - 1, acc); gfx_text(x, 3, AG[g].name, C_BG, -1); }
        else gfx_text(x, 3, AG[g].name, C_DIM, -1);
        ui_hit(x, 3, len, g, hit_group);
        x += len + 2;
    }
    if (a_focus != 2) draw_keys(x - 1, 3, "</>");
    /* the group's commands: Up/Down, or a letter jumps */
    const AGroup *gp = &AG[a_grp];
    for (int i = 0; i < gp->n && i < 14; i++) {
        int on = i == a_cmd, row = 4 + i;
        int bg = on ? (a_focus == 1 ? C_SEL : C_PANEL) : -1;
        if (on) gfx_rows(row, 1, bg);
        gfx_text(1, row, on ? ">" : " ", C_HI, bg);
        if (!a_player) gfx_text(3, row, "/", C_MAG, bg);
        gfx_text(4, row, gp->c[i].name, on ? C_HI : C_FG, bg);
        gfx_text(15, row, gp->c[i].desc, on ? C_FG : C_DIM, bg);
        ui_hit(1, row, COLS - 2, i, hit_cmd);
    }
    /* the chosen command: its values and the line it will run */
    const ACmd *c = cur_cmd();
    gfx_rows(18, 1, C_PANEL);
    draw_keys(1, 18, a_focus == 2 ? "VALUES   Up/Dn:value  </>:change  Ent:run  Esc:back" : a_nargs ? "Ent:set values  </>:group  Up/Dn  Esc:back" : "Ent:run  </>:group  Up/Dn  Esc:back");
    if (!a_nargs) gfx_text(2, 19, "No values: Enter (or Run) runs it.", C_DIM, -1);
    for (int f = 0; f < a_nargs; f++) {
        int i = a_arg[f], on = a_focus == 2 && f == a_field, row = 19 + f;
        char lb[20]; arg_label(c->arg[i], lb, sizeof lb);
        const char *ch = arg_choices(c->arg[i]);
        gfx_text(1, row, on ? ">" : " ", C_HI, -1);
        gfx_textf(3, row, on ? C_HI : C_DIM, -1, "%-11.11s", lb);
        int bg = on ? C_SEL : C_PANEL;
        ui_hit(1, row, 13, f, hit_field);
        if (steppable(c->arg[i])) {
            gfx_textf(17, row, ch ? C_CYAN : C_FG, bg, " %-14.14s ", a_val[i]);
            arrow(15, row, f, -1); arrow(33, row, f, 1);
        } else gfx_textf(15, row, C_FG, bg, " %-16.16s%s", a_val[i], on ? "_" : " ");
        if (on) gfx_text(36, row, steppable(c->arg[i]) ? "</> or click < >" : "type it", C_DIM, -1);
    }
    char cmd[64]; build(cmd, sizeof cmd);
    gfx_textf(1, 23, acc, -1, "> %.50s", cmd);
    /* the buttons */
    int bx = 1, by = 24;
    gfx_round(bx * CW, ROWY(by) + 1, 7 * CW, CH - 1, acc); gfx_text(bx + 2, by, "Run", C_BG, -1);
    ui_hit(bx, by, 7, 0, hit_run);
    gfx_round((bx + 9) * CW, ROWY(by) + 1, 8 * CW, CH - 1, C_DARK); gfx_text(bx + 11, by, "Back", C_FG, -1);
    ui_hit(bx + 9, by, 8, 0, hit_back);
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

/* a letter: the next command starting with it, in this group first, then the others */
static int jump(int k) {
    if (k >= 'A' && k <= 'Z') k += 32;
    for (int s = 1; s <= 64; s++) {
        int g = a_grp, i = a_cmd + s, guard = 0;
        while (i >= AG[g].n && guard++ < NAG) { i -= AG[g].n; g = (g + 1) % NAG; }
        if (AG[g].c[i].name[0] == k) { a_grp = g; a_cmd = i; load_cmd(); return 1; }
    }
    return 0;
}

int admin_typing(void) { return a_focus == 2; }
int key_admin(int k) {
    const AGroup *gp = &AG[a_grp];
    if (a_focus != 2) {
        if (k == K_LEFT) { a_grp = (a_grp + NAG - 1) % NAG; a_cmd = 0; load_cmd(); return 1; }
        if (k == K_RIGHT || k == K_TAB) { a_grp = (a_grp + 1) % NAG; a_cmd = 0; load_cmd(); return 1; }
        if (k == K_UP) { a_cmd = (a_cmd + gp->n - 1) % gp->n; load_cmd(); return 1; }
        if (k == K_DOWN) { a_cmd = (a_cmd + 1) % gp->n; load_cmd(); return 1; }
        if (k == K_ENTER) {
            if (a_nargs) { a_focus = 2; a_field = 0; a_fresh = 1; return 1; }
            run_it(); return 1;
        }
        if (k == K_ESC) { menu_close(); return 1; }
        if ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z')) { if (!jump(k)) ui_msg(C_DIM, "No command starts with %c", k); return 1; }
        return 0;   /* the hub numbers, Space and the rest work as usual */
    }
    /* the values: everything typed goes into them */
    int i = a_arg[a_field];
    int is_ch = arg_choices(cur_cmd()->arg[i]) != NULL;
    if (k == K_ESC) { a_focus = 1; return 1; }
    if (k == K_UP) { if (a_field > 0) a_field--; else a_focus = 1; a_fresh = 1; return 1; }
    if (k == K_DOWN || k == K_TAB) { if (a_field < a_nargs - 1) a_field++; a_fresh = 1; return 1; }
    if (k == K_ENTER) { run_it(); return 1; }
    if (k == K_LEFT || k == K_RIGHT) { value_step(a_field, k == K_LEFT ? -1 : 1); return 1; }
    if (is_ch && k == ' ') { step_choice(a_field, 1); return 1; }
    if (k == K_BS || k == K_DEL) {
        int l = (int)strlen(a_val[i]); a_fresh = 0;
        if (l) a_val[i][l - 1] = 0; else if (k == K_BS) a_focus = 1;
        return 1;
    }
    if (k >= 32 && k < 127 && k != ' ' && !is_ch) {
        if (a_fresh) { a_val[i][0] = 0; a_fresh = 0; }
        int l = (int)strlen(a_val[i]);
        if (l < (int)sizeof a_val[i] - 1) { a_val[i][l] = (char)k; a_val[i][l + 1] = 0; }
        return 1;
    }
    return 1;   /* keep hub keys and the rest from firing while typing */
}

#ifdef PM_NATIVE
/* the sandbox commands for an app that draws its own */
int adx_groups(void) { return NAG_ADMIN; }
const char *adx_group(int g, int *n) { *n = ADMIN_G[g].n; return ADMIN_G[g].name; }
const char *adx_cmd(int g, int i) {                    /* NULL = needs typing */
    const ACmd *c = &ADMIN_G[g].c[i];
    return !strcmp(c->name, "rename") || !strcmp(c->name, "day") || !strcmp(c->name, "log") || strstr(c->desc, "fund's") || strstr(c->desc, "Remove a fund") ? NULL : c->desc;
}
void adx_pick(int g, int i) { a_player = 0; a_grp = g; a_cmd = i; load_cmd();
    for (int f = 0; f < a_nargs; f++) if (strchr(cur_cmd()->arg[a_arg[f]], '#') && !strncmp(cur_cmd()->arg[a_arg[f]], "#Coin", 5) && !(U.cur < G.nassets && G.a[U.cur].crypto)) value_step(f, 1); }
int adx_arg(int f, char *label, int len, const char **val) {   /* 0 = no more, 2 = not settable without typing */
    if (f >= a_nargs) return 0;
    arg_label(cur_cmd()->arg[a_arg[f]], label, len); *val = a_val[a_arg[f]];
    return steppable(cur_cmd()->arg[a_arg[f]]) ? 1 : 2;
}
void adx_step(int f, int d) { if (f >= 0 && f < a_nargs) value_step(f, d); }
void adx_run(void) { char c[96]; build(c, sizeof c); run_command(c); }
#endif
