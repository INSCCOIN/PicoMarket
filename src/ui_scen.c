/* Scenarios & challenges: the picker on the main menu, the editor for the
 * player's own, and the goal screen (F6 or `goal`) with progress and, at the
 * end, the result. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "ui.h"

#define LIST_ROWS 12                     /* rows of the picker list on screen */

/* the picker's rows: built-in scenarios, the player's own, then three actions */
static int n_custom = -1;                /* -1 = read the folder again */
static Custom SEL;                       /* the selected custom entry, loaded */
static int sel_loaded = -2;              /* which entry SEL holds */
static char sel_file[40];
static int confirm_del;

static int rows_total(void) { return NUM_SCEN + n_custom + 3; }
static int row_random(void) { return NUM_SCEN + n_custom; }
static int row_code(void)   { return NUM_SCEN + n_custom + 1; }
static int row_create(void) { return NUM_SCEN + n_custom + 2; }

static void refresh(void) {
    n_custom = custom_count();
    if (n_custom > MAX_CUSTOM) n_custom = MAX_CUSTOM;
    sel_loaded = -2;
    if (U.scn_sel >= rows_total()) U.scn_sel = rows_total() - 1;
}

/* the selected custom entry, or NULL */
static const Custom *sel_custom(void) {
    int k = U.scn_sel - NUM_SCEN;
    if (k < 0 || k >= n_custom) return NULL;
    if (sel_loaded != k) {
        sel_loaded = k;
        if (!custom_nth(k, sel_file, sizeof sel_file) || !custom_load(sel_file, &SEL)) { sel_loaded = -3; return NULL; }
    }
    return &SEL;
}

/* draw text word-wrapped to `width` columns; returns rows used */
static int wrap(int col, int row, int width, int maxrows, const char *s, int fg) {
    int used = 0;
    while (*s && used < maxrows) {
        while (*s == ' ') s++;
        int n = (int)strlen(s);
        if (n > width) {
            n = width;
            while (n > 0 && s[n] != ' ') n--;
            if (n == 0) n = width;
        }
        char line[64]; if (n > 63) n = 63;
        memcpy(line, s, n); line[n] = 0;
        gfx_text(col, row + used, line, fg, -1);
        s += n; used++;
    }
    return used;
}

static void started(void) {
    U.have_game = 1;
    U.screen = SCR_GOAL; U.msel = U.mscroll = 0; U.cur = 0;
    U.running = 0; U.speed = CFG.speed; U.custom_ms = 0;
    ui_msg(C_HI, "Space starts the clock. F6 shows this goal again.");
}

void scen_open(void) {
    records_load();
    U.screen = SCR_SCEN;
    confirm_del = 0;
    refresh();
    if (!U.scn_code[0]) snprintf(U.scn_code, sizeof U.scn_code, "%06lu", (unsigned long)scn_random_code());
}

/* ================= the editor ================= */
enum { F_TYPE, F_NAME, F_DESC, H_WORLD, F_SEED, F_CASH, F_NS, F_NC, F_NB,
       H_START, F_PHASE, F_RATE, F_INFL, F_CURVE, F_CMOOD, F_DEBT, F_CPCT,
       H_GOAL, F_GOAL, F_TARGET, F_MONTHS,
       H_RULES, F_NOSHORT, F_NOCRYPTO, F_NOOPTS, F_NOFUT, F_INV, F_FLOOR,
       H_DONE, F_SAVE, F_PLAY, F_SHARE, NUM_EF };

static Custom ED;
static char ed_orig[CUSTOM_NAME];        /* the file being edited ("" = a new one) */
static int ed_origtype, ed_sel, ed_scroll, ed_typing, ed_confirm, ed_back, ed_dirty;
static char ed_code[32];

static int is_header(int f) { return f == H_WORLD || f == H_START || f == H_GOAL || f == H_RULES || f == H_DONE; }
static int hidden(int f) { return ED.type == CT_CHAL && f >= H_START && f <= F_CPCT; }

static void editor_open(const Custom *c, int is_file, int back) {
    ED = *c;
    if (is_file) { snprintf(ed_orig, sizeof ed_orig, "%s", c->name); ed_origtype = c->type; }
    else { ed_orig[0] = 0; ED.tried = ED.won = 0; ED.best = 0; }
    ed_sel = F_NAME; ed_scroll = 0; ed_typing = 0; ed_confirm = 0; ed_dirty = !is_file; ed_code[0] = 0;
    ed_back = back;
    U.screen = SCR_EDIT;
}

static const char *ANYTXT = "as generated";

static void field_text(int f, char *v, int len) {
    const Custom *c = &ED;
    v[0] = 0;
    switch (f) {
        case F_TYPE: snprintf(v, len, "%s", c->type == CT_SCEN ? "Scenario (.scn)" : "Challenge (.chal)"); break;
        case F_NAME: snprintf(v, len, "%.23s%s", c->name, ed_typing && ed_sel == F_NAME ? "_" : ""); break;
        case F_DESC:
            if (ed_typing && ed_sel == F_DESC) snprintf(v, len, "(typing, see below)");
            else snprintf(v, len, "%.26s%s", c->desc[0] ? c->desc : "-", strlen(c->desc) > 26 ? "..." : "");
            break;
        case F_SEED: snprintf(v, len, "%lu", (unsigned long)c->seed); break;
        case F_CASH: fmt_money(v, cash_of(c->ci)); break;
        case F_NS: snprintf(v, len, "%d", c->ns); break;
        case F_NC: snprintf(v, len, "%d", c->nc); break;
        case F_NB: snprintf(v, len, "%d", c->nb); break;
        case F_PHASE: snprintf(v, len, "%s", c->phase < NUM_PHASES ? phase_name(c->phase) : ANYTXT); break;
        case F_RATE: if (c->rate == CX_ANY_RATE) snprintf(v, len, "%s", ANYTXT); else snprintf(v, len, "%.2f%%", c->rate * 0.25); break;
        case F_INFL: if (c->infl == CX_ANY_INFL) snprintf(v, len, "%s", ANYTXT); else snprintf(v, len, "%.1f%%", c->infl * 0.5 - 2); break;
        case F_CURVE: snprintf(v, len, "%s", c->curve == 1 ? "normal" : c->curve == 2 ? "inverted" : ANYTXT); break;
        case F_CMOOD: snprintf(v, len, "%s", c->cmood == 1 ? "boom, near the top" : c->cmood == 2 ? "bust" : ANYTXT); break;
        case F_DEBT: snprintf(v, len, c->distress ? "%d companies" : "none", c->distress); break;
        case F_CPCT: snprintf(v, len, c->cpct ? "%d%% of cash" : "none", c->cpct * 10); break;
        case F_GOAL: {
            static const char *const G_[NUM_GL] = { "Reach a net worth", "Finish with at least", "Beat the index fund",
                                                    "Profit on short sales", "League place", "Win rate" };
            snprintf(v, len, "%s", G_[c->goal % NUM_GL]); break;
        }
        case F_TARGET: tv_text(v, len, c->goal, c->tv); break;
        case F_MONTHS: snprintf(v, len, "%d month%s (%d days)", c->months, c->months == 1 ? "" : "s", c->months * 21); break;
        case F_NOSHORT: snprintf(v, len, "%s", c->restr & R_SHORT ? "yes" : "no"); break;
        case F_NOCRYPTO: snprintf(v, len, "%s", c->restr & R_CRYPTO ? "yes" : "no"); break;
        case F_NOOPTS: snprintf(v, len, "%s", c->restr & R_OPTS ? "yes" : "no"); break;
        case F_NOFUT: snprintf(v, len, "%s", c->restr & R_FUT ? "yes" : "no"); break;
        case F_INV: snprintf(v, len, c->inv ? "at least %d%%" : "no rule", c->inv * 5); break;
        case F_FLOOR: snprintf(v, len, c->flr ? "%d%% of start" : "none", c->flr * 5); break;
        default: break;
    }
}

static const char *const LABEL[NUM_EF] = {
    "Type", "Name (file name)", "Description", "WORLD", "Seed", "Starting cash", "Stocks", "Coins", "AI funds",
    "STARTING CONDITIONS", "Economy", "Policy rate", "Inflation", "Yield curve", "Crypto market", "Debt-laden firms",
    "Start in crypto", "GOAL", "Goal", "Target", "Time limit", "RULES", "No shorting", "No crypto", "No options",
    "No futures", "Stay invested", "Floor", "DONE", "SAVE", "PLAY NOW", "SHOW SHARE CODE",
};

static const char *const HINT[NUM_EF] = {
    "Scenario: a world with starting conditions. Challenge: a goal on a world from its seed.",
    "Enter, then type. Letters, digits, spaces, - _ ( ) ! &. The file is Challenges/NAME.",
    "Enter, then type up to 99 characters. Shown in the picker.",
    "", "Same seed and settings, same world. Type digits or Left/Right.", "Left/Right: 100 to 1,000,000,000.",
    "", "", "", "",
    "The phase of the business cycle at the start.", "The central bank's rate at the start.",
    "Inflation at the start. Hot inflation brings hikes.", "Inverted: 10-year yield below the 2-year.",
    "A boom near the top crashes within weeks.", "Companies in debt and losing money: crises, bankruptcies.",
    "Start with part of your cash spread over the coins.", "",
    "Reach and short-sale goals win as soon as they are met; the rest at the end.",
    "Left/Right to change.", "Time limit: 1 to 24 months of 21 trading days.", "",
    "", "", "", "", "Share of net worth that must be invested (T-bills don't count).",
    "Lose at once if net worth falls below this.", "",
    "Writes Challenges/NAME.scn or .chal to disk.", "Start it now (saved or not).",
    "A code with everything but the name and description.",
};

static int default_tv(int goal) {
    switch (goal) {
        case GL_REACH: case GL_END: { int t = 0; while (tv_target(goal, t) < 1.5f && t < 40) t++; return t; }
        case GL_INDEX: return 5;
        case GL_SHORT: return 10;
        case GL_RANK: return 3;
        default: return 60;
    }
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void change(int f, int d) {
    Custom *c = &ED;
    switch (f) {
        case F_TYPE: c->type = !c->type; break;
        case F_SEED: { long s = (long)c->seed + d; if (s < 0) s = 999999; if (s > 999999) s = 0; c->seed = (uint32_t)s; break; }
        case F_CASH: c->ci = (uint8_t)clampi(c->ci + d, 0, 21); break;
        case F_NS: c->ns = (uint16_t)clampi(c->ns + 2 * d, 0, MAX_STOCKS); break;
        case F_NC: c->nc = (uint16_t)clampi(c->nc + d, 0, MAX_COINS); break;
        case F_NB: c->nb = (uint16_t)clampi(c->nb + 2 * d, 0, MAX_BROKERS); break;
        case F_PHASE: { int p = c->phase < NUM_PHASES ? c->phase : -1; p += d; if (p < -1) p = NUM_PHASES - 1; if (p >= NUM_PHASES) p = -1;
                        c->phase = (uint8_t)(p < 0 ? CX_ANY_PHASE : p); break; }
        case F_RATE: { int r = c->rate == CX_ANY_RATE ? -1 : c->rate; r = clampi(r + d, -1, 62); c->rate = (uint8_t)(r < 0 ? CX_ANY_RATE : r); break; }
        case F_INFL: { int r = c->infl == CX_ANY_INFL ? -1 : c->infl; r = clampi(r + d, -1, 30); c->infl = (uint8_t)(r < 0 ? CX_ANY_INFL : r); break; }
        case F_CURVE: c->curve = (uint8_t)((c->curve + 3 + d) % 3); break;
        case F_CMOOD: c->cmood = (uint8_t)((c->cmood + 3 + d) % 3); break;
        case F_DEBT: c->distress = (uint8_t)clampi(c->distress + d, 0, 16); break;
        case F_CPCT: c->cpct = (uint8_t)clampi(c->cpct + d, 0, 9); break;
        case F_GOAL: c->goal = (uint8_t)((c->goal + NUM_GL + d) % NUM_GL); c->tv = (uint8_t)default_tv(c->goal); break;
        case F_TARGET: c->tv = (uint8_t)tv_step(c->goal, c->tv, d); break;
        case F_MONTHS: c->months = (uint8_t)clampi(c->months + d, 1, 24); break;
        case F_NOSHORT: c->restr ^= R_SHORT; break;
        case F_NOCRYPTO: c->restr ^= R_CRYPTO; break;
        case F_NOOPTS: c->restr ^= R_OPTS; break;
        case F_NOFUT: c->restr ^= R_FUT; break;
        case F_INV: c->inv = (uint8_t)clampi(c->inv + d, 0, 19); break;
        case F_FLOOR: c->flr = (uint8_t)clampi(c->flr + d, 0, 19); break;
        default: return;
    }
    if (c->ns == 0 && c->nc < 2) c->nc = 2;                 /* a world needs something to trade */
    if (c->goal == GL_RANK && c->tv > c->nb + 1) c->tv = (uint8_t)(c->nb + 1 > 0 ? c->nb + 1 : 1);
    ed_dirty = 1; ed_confirm = 0; ed_code[0] = 0;
}

static void trim_name(char *s) {
    int n = (int)strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
    int k = 0; while (s[k] == ' ') k++;
    if (k) memmove(s, s + k, strlen(s + k) + 1);
}

static void editor_save(void) {
    trim_name(ED.name);
    if (!ED.name[0]) { ui_msg(C_DN, "Give it a name first"); ed_sel = F_NAME; return; }
    if (!plat_fs_ready()) { ui_msg(C_DN, "Can't write the save folder"); return; }
    int same = ed_orig[0] && !strcmp(ED.name, ed_orig) && ED.type == ed_origtype;
    int exists = custom_exists(&ED);
    if (!same && exists && !ed_confirm) {
        ui_msg(C_ORANGE, "%s exists: Enter again to replace it", ED.name);
        ed_confirm = 1; return;
    }
    if (!same && !exists && custom_count() >= MAX_CUSTOM) { ui_msg(C_DN, "%d saved already: delete one first", MAX_CUSTOM); return; }
    if (!custom_save(&ED)) { ui_msg(C_DN, "Save failed"); return; }
    if (ed_orig[0] && !same) {                       /* renamed, or the type changed: the old file goes */
        Custom old = ED;
        snprintf(old.name, sizeof old.name, "%s", ed_orig); old.type = (uint8_t)ed_origtype;
        custom_delete(&old);
    }
    snprintf(ed_orig, sizeof ed_orig, "%s", ED.name); ed_origtype = ED.type;
    ed_dirty = 0; ed_confirm = 0;
    char fn[64]; custom_file(fn, sizeof fn, &ED);
    ui_msg(C_UP, "Saved %s", fn);
    n_custom = -1;
}

void scr_edit(void) {
    char ttl[24]; snprintf(ttl, sizeof ttl, "%s %s", ed_orig[0] ? "EDIT" : "NEW", ED.type == CT_SCEN ? "SCENARIO" : "CHALLENGE");
    ui_title(ttl, ed_dirty ? "unsaved" : NULL, C_ORANGE);
    int vis[NUM_EF], nv = 0, at = 0;
    for (int f = 0; f < NUM_EF; f++) if (!hidden(f)) { if (f == ed_sel) at = nv; vis[nv++] = f; }
    const int R0 = 2, NR = 17;
    if (at < ed_scroll) ed_scroll = at;
    if (at >= ed_scroll + NR) ed_scroll = at - NR + 1;
    for (int i = 0; i < NR && ed_scroll + i < nv; i++) {
        int f = vis[ed_scroll + i], row = R0 + i;
        if (is_header(f)) { gfx_text(0, row, LABEL[f], C_DIM, -1); continue; }
        int sel = f == ed_sel;
        if (sel) hl_row(row, C_SEL);
        if (f >= F_SAVE) { gfx_text(2, row, LABEL[f], C_UP, -1); continue; }
        gfx_text(2, row, LABEL[f], C_FG, -1);
        char v[48]; field_text(f, v, sizeof v);
        int typing = ed_typing && sel;
        gfx_textf(20, row, typing ? C_CYAN : C_HI, -1, (typing || f == F_NAME || f == F_DESC) ? "%s" : "< %s >", v);
    }
    if (nv > NR) gfx_textf(48, R0, C_DIM, -1, "%d/%d", at + 1, nv);
    int r = 20;
    if (ed_typing && ed_sel == F_DESC) {
        char d[CUSTOM_DESC + 2]; snprintf(d, sizeof d, "%s_", ED.desc);
        wrap(0, r, 52, 3, d, C_CYAN);
    } else if (ed_code[0]) {
        gfx_text(0, r, "Share code:", C_DIM, -1);
        gfx_text(0, r + 1, ed_code, C_HI, -1);
    } else wrap(0, r, 52, 3, HINT[ed_sel], C_DIM);
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, 23, U.msg, U.msg_col, -1);
    draw_keys(0, 25, ed_typing ? "Ent:done Esc:done Backspace:delete" : "Up/Dn </>:change Ent:select Esc:back");
}

static int visible_step(int d) {
    int f = ed_sel;
    do { f += d; } while (f >= 0 && f < NUM_EF && (hidden(f) || is_header(f)));
    return f >= 0 && f < NUM_EF ? f : ed_sel;
}

int key_edit(int k) {
    if (ed_typing) {
        char *s = ed_sel == F_NAME ? ED.name : ED.desc;
        int cap = ed_sel == F_NAME ? CUSTOM_NAME - 1 : CUSTOM_DESC - 1;
        int n = (int)strlen(s);
        if (k == K_ENTER || k == K_ESC) { ed_typing = 0; if (ed_sel == F_NAME) trim_name(ED.name); return 1; }
        if (k == K_BS) { if (n) s[n - 1] = 0; ed_dirty = 1; ed_confirm = 0; return 1; }
        int ok = ed_sel == F_NAME ? name_ok_char(k) : (k >= 32 && k < 127);
        if (ok && n < cap) { s[n] = (char)k; s[n + 1] = 0; ed_dirty = 1; ed_confirm = 0; }
        return 1;
    }
    if (k == K_UP) { ed_sel = visible_step(-1); ed_confirm = 0; return 1; }
    if (k == K_DOWN) { ed_sel = visible_step(1); ed_confirm = 0; return 1; }
    if (k == K_PGUP) { for (int i = 0; i < 8; i++) ed_sel = visible_step(-1); return 1; }
    if (k == K_PGDN) { for (int i = 0; i < 8; i++) ed_sel = visible_step(1); return 1; }
    if (k == K_ESC) {
        if (ed_back == SCR_SCEN) refresh();
        U.screen = ed_back;
        return 1;
    }
    if (k == K_LEFT || k == K_RIGHT) { change(ed_sel, k == K_RIGHT ? 1 : -1); if (hidden(ed_sel)) ed_sel = F_TYPE; return 1; }
    if (ed_sel == F_SEED && ((k >= '0' && k <= '9') || k == K_BS)) {
        unsigned long v = k == K_BS ? ED.seed / 10 : ED.seed * 10 + (unsigned long)(k - '0');
        if (v > 999999) v = (unsigned long)(k - '0');
        ED.seed = (uint32_t)v; ed_dirty = 1; ed_code[0] = 0;
        return 1;
    }
    if ((ed_sel == F_NAME || ed_sel == F_DESC) && k != K_ENTER && k >= 32 && k < 127) {   /* typing starts at once */
        ed_typing = 1;
        return key_edit(k);
    }
    if (k != K_ENTER) return 0;
    switch (ed_sel) {
        case F_NAME: case F_DESC: ed_typing = 1; break;
        case F_SAVE: editor_save(); break;
        case F_PLAY:
            trim_name(ED.name);
            if (!ED.name[0]) snprintf(ED.name, sizeof ED.name, "%s", ED.type == CT_SCEN ? "Untitled scenario" : "Untitled challenge");
            if ((ED.restr & R_SHORT) == 0 && ED.goal == GL_SHORT && !CFG.f_short) { ui_msg(C_DN, "Turn on short selling in Settings first"); break; }
            cpu_boost();
            scn_apply(&ED, SK_CUSTOM, !ed_dirty && ed_orig[0] ? 1 : 0);
            started();
            break;
        case F_SHARE: share_encode(&ED, ed_code, sizeof ed_code); break;
        default: change(ed_sel, 1); break;
    }
    return 1;
}

/* open the editor on the running game's scenario or challenge, to keep it */
void editor_save_as(void) {
    Custom c = G.scn.def;
    if (!c.name[0]) { char t[40]; scn_title(t, sizeof t); snprintf(c.name, sizeof c.name, "%.23s", t); }
    for (char *p = c.name; *p; p++) if (!name_ok_char((unsigned char)*p)) *p = ' ';   /* "Scenario: X" -> "Scenario  X" */
    editor_open(&c, 0, SCR_GOAL);
    ed_typing = 0;
    ui_msg(C_HI, "Rename it if you like, then SAVE");
}

/* ================= the picker ================= */
void scr_scen(void) {
    if (n_custom < 0) refresh();
    char yours[20]; snprintf(yours, sizeof yours, "%d of yours", n_custom);
    ui_title("SCENARIOS & CHALLENGES", n_custom ? yours : NULL, C_LIGHT);
    int total = rows_total();
    int top = U.scn_scroll;
    if (U.scn_sel < top) top = U.scn_sel;
    if (U.scn_sel >= top + LIST_ROWS) top = U.scn_sel - LIST_ROWS + 1;
    U.scn_scroll = top;
    char file[40];
    for (int i = 0; i < LIST_ROWS && top + i < total; i++) {
        int it = top + i, row = 2 + i, sel = U.scn_sel == it;
        if (sel) hl_row(row, C_SEL);
        if (it < NUM_SCEN) {
            gfx_textf(1, row, C_FG, -1, "%d. %s", it + 1, SCEN_NAME[it]);
            if (REC.sdone[it]) gfx_textf(32, row, C_UP, -1, "won x%u best %+.0f%%", REC.sdone[it], REC.best[it]);
            else if (REC.stried[it]) gfx_textf(32, row, C_DIM, -1, "tried x%u", REC.stried[it]);
        } else if (it < row_random()) {
            if (custom_nth(it - NUM_SCEN, file, sizeof file)) {
                char *dot = strrchr(file, '.');
                int chal = dot && !strcasecmp(dot, ".chal");
                if (dot) *dot = 0;
                gfx_textf(1, row, C_HI, -1, "* %s", file);
                gfx_text(32, row, chal ? "challenge" : "scenario", C_DIM, -1);
            }
        } else if (it == row_random()) gfx_text(1, row, "Random challenge", C_CYAN, -1);
        else if (it == row_code()) gfx_textf(1, row, C_CYAN, -1, "Code  < %s%s >", U.scn_code, sel ? "_" : "");
        else gfx_text(1, row, "+ Create your own", C_UP, -1);
    }
    if (top > 0) gfx_text(51, 2, "^", C_DIM, -1);
    if (top + LIST_ROWS < total) gfx_text(51, 1 + LIST_ROWS, "v", C_DIM, -1);

    int r = 3 + LIST_ROWS;
    gfx_rows(r, 1, C_PANEL);
    const Custom *c = sel_custom();
    if (U.scn_sel < NUM_SCEN) {
        gfx_text(0, r, SCEN_NAME[U.scn_sel], C_HI, C_PANEL);
        for (int k = 0; k < 4; k++) gfx_text(0, r + 1 + k, SCEN_DESC[U.scn_sel][k], C_FG, -1);
        if (U.scn_sel == 2 && !CFG.f_short) gfx_text(0, r + 5, "Needs short selling: turn it on in Settings.", C_ORANGE, -1);
    } else if (c) {
        gfx_text(0, r, c->name, C_HI, C_PANEL);
        int used = wrap(0, r + 1, 52, 3, c->desc[0] ? c->desc : "(no description)", C_FG);
        char g[40]; tv_text(g, sizeof g, c->goal, c->tv);
        static const char *const GN[NUM_GL] = { "reach", "finish with", "beat the index", "short profits", "league", "win rate" };
        gfx_textf(0, r + 1 + used, C_DIM, -1, "Goal: %s %s in %d month%s", GN[c->goal % NUM_GL], g, c->months, c->months == 1 ? "" : "s");
        if (c->won) gfx_textf(0, r + 5, C_UP, -1, "Won x%u of %u. Best %+.1f%%", c->won, c->tried, c->best);
        else if (c->tried) gfx_textf(0, r + 5, C_DIM, -1, "Tried x%u", c->tried);
    } else if (U.scn_sel == row_create()) {
        gfx_text(0, r, "Create your own", C_HI, C_PANEL);
        wrap(0, r + 1, 52, 4, "A scenario (world, starting conditions, goal and rules) or a challenge (goal and rules on a world from a seed), saved in PicoMarket/Challenges.", C_FG);
    } else {
        gfx_text(0, r, "Challenges and share codes", C_HI, C_PANEL);
        wrap(0, r + 1, 52, 4, "A six-digit code makes a challenge: same code, same world and goal. A share code (letters and digits) brings in someone else's scenario.", C_FG);
    }
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, 22, U.msg, U.msg_col, -1);
    else if (!plat_fs_ready()) gfx_text(0, 22, "Save folder not writable: yours can't be saved.", C_ORANGE, -1);
    else gfx_textf(0, 22, C_DIM, -1, "Challenges won: %u of %u. Admin use = unranked.", REC.cwon, REC.cplayed);
    if (U.scn_sel == row_code()) gfx_text(0, 24, "Type a 6-digit code or a share code. Enter starts.", C_DIM, -1);
    else if (U.scn_sel < row_random()) draw_keys(0, 24, U.scn_sel < NUM_SCEN ? "Ent:play C:copy S:share code" : "Ent:play E:edit C:copy D:delete S:share");
    else draw_keys(0, 24, "Ent:start");
    draw_keys(0, 25, "Up/Dn PgUp/PgDn Esc:back");
}

static int start_code(void) {
    const char *s = U.scn_code;
    int digits = 1, n = 0;
    for (const char *p = s; *p; p++, n++) if (!isdigit((unsigned char)*p)) digits = 0;
    if (digits && n == 6) {
        uint32_t code = (uint32_t)strtoul(s, NULL, 10);
        if (code < 100000) { ui_msg(C_DN, "A challenge code is 100000 to 999999"); return 0; }
        cpu_boost(); scn_challenge(code);
        return 1;
    }
    Custom c;
    if (!share_decode(s, &c)) { ui_msg(C_DN, "Not a valid code: check it and try again"); return 0; }
    if (c.goal == GL_SHORT && !CFG.f_short) { ui_msg(C_DN, "Turn on short selling in Settings first"); return 0; }
    cpu_boost(); scn_apply(&c, SK_CUSTOM, 0);
    return 1;
}

/* the screen is taking typed text: 2 = letters, for the on-screen keyboard */
int scen_typing(void) {
    if (U.screen == SCR_EDIT) return ed_typing ? 2 : 0;
    if (U.screen == SCR_SCEN && n_custom >= 0 && U.scn_sel == row_code()) return 2;
    return 0;
}
int key_scen(int k) {
    if (n_custom < 0) refresh();
    int total = rows_total();
    if (k != 'd' && k != 'D') confirm_del = 0;
    if (k == K_UP) { U.scn_sel = (U.scn_sel + total - 1) % total; return 1; }
    if (k == K_DOWN) { U.scn_sel = (U.scn_sel + 1) % total; return 1; }
    if (k == K_PGUP) { U.scn_sel = U.scn_sel > LIST_ROWS ? U.scn_sel - LIST_ROWS : 0; return 1; }
    if (k == K_PGDN) { U.scn_sel = U.scn_sel + LIST_ROWS < total ? U.scn_sel + LIST_ROWS : total - 1; return 1; }
    if (k == K_ESC) { U.screen = SCR_MENU; return 1; }
    if (U.scn_sel == row_code()) {
        int n = (int)strlen(U.scn_code);
        static int fresh = 1;
        if (isalnum(k) || k == '-') {
            if (fresh) n = 0;                        /* typing replaces the code shown */
            fresh = 0;
            if (n < (int)sizeof U.scn_code - 1) { U.scn_code[n] = (char)toupper(k); U.scn_code[n + 1] = 0; }
            return 1;
        }
        if (k == K_BS && n > 0) { U.scn_code[n - 1] = 0; fresh = 0; return 1; }
        if (k == K_LEFT || k == K_RIGHT) {
            long v = strtol(U.scn_code, NULL, 10) + (k == K_RIGHT ? 1 : -1);
            if (v < 100000) v = 999999;
            if (v > 999999) v = 100000;
            snprintf(U.scn_code, sizeof U.scn_code, "%06ld", v); fresh = 1; return 1;
        }
        if (k == K_ENTER) { if (start_code()) { fresh = 1; started(); } return 1; }
        return 0;
    }
    int built = U.scn_sel < NUM_SCEN;
    const Custom *c = built ? NULL : sel_custom();
    if ((k == 'c' || k == 'C') && (built || c)) {          /* start from a copy */
        Custom cp;
        if (built) custom_builtin(U.scn_sel, &cp); else cp = *c;
        char nm[CUSTOM_NAME]; snprintf(nm, sizeof nm, "%.18s copy", cp.name);
        snprintf(cp.name, sizeof cp.name, "%s", nm);
        editor_open(&cp, 0, SCR_SCEN);
        return 1;
    }
    if ((k == 's' || k == 'S') && (built || c)) {
        Custom cp; char code[32];
        if (built) custom_builtin(U.scn_sel, &cp); else cp = *c;
        share_encode(&cp, code, sizeof code);
        snprintf(U.scn_code, sizeof U.scn_code, "%s", code);
        ui_msg(C_HI, "Share code: %s", code);
        return 1;
    }
    if ((k == 'e' || k == 'E') && c) { editor_open(c, 1, SCR_SCEN); return 1; }
    if ((k == 'd' || k == 'D') && c) {
        if (!confirm_del) { confirm_del = 1; ui_msg(C_ORANGE, "Press D again to delete %s", c->name); return 1; }
        confirm_del = 0;
        ui_msg(custom_delete(c) ? C_UP : C_DN, "Deleted %s", c->name);
        refresh();
        return 1;
    }
    if (k != K_ENTER) return 0;
    if (built) {
        if (U.scn_sel == 2 && !CFG.f_short) { ui_msg(C_DN, "Turn on short selling in Settings first"); return 1; }
        cpu_boost(); scn_start(U.scn_sel);
    } else if (c) {
        if (c->goal == GL_SHORT && !CFG.f_short) { ui_msg(C_DN, "Turn on short selling in Settings first"); return 1; }
        Custom cp = *c;
        cpu_boost(); scn_apply(&cp, SK_CUSTOM, 1);
    } else if (U.scn_sel == row_random()) {
        uint32_t code = scn_random_code();
        snprintf(U.scn_code, sizeof U.scn_code, "%06lu", (unsigned long)code);
        cpu_boost(); scn_challenge(code);
    } else if (U.scn_sel == row_create()) {
        Custom nc; custom_default(&nc);
        editor_open(&nc, 0, SCR_SCEN);
        ed_typing = 1;
        return 1;
    } else return 1;
    started();
    return 1;
}

/* ================= goal screen ================= */
void scr_goal(void) {
    const Scn *s = &G.scn;
    char b[64];
    scn_title(b, sizeof b);
    gfx_text(0, 2, b, C_HI, -1);
    if (!s->kind) {
        gfx_text(0, 4, "No goal in this game: it is free play.", C_FG, -1);
        gfx_text(0, 5, "Main menu > Scenarios & challenges to start one.", C_DIM, -1);
        return;
    }
    if (s->kind == SK_SCENARIO)
        for (int k = 0; k < 4; k++) gfx_text(0, 4 + k, SCEN_DESC[s->id % NUM_SCEN][k], C_DIM, -1);
    else if (s->kind == SK_CUSTOM && s->def.desc[0]) wrap(0, 4, 52, 4, s->def.desc, C_DIM);
    int r = 9;
    scn_goal_text(b, sizeof b);
    gfx_textf(0, r, C_FG, -1, "Goal:  %s", b);
    int left = s->start_day + s->days - G.day;
    if (s->state == SS_RUNNING) gfx_textf(0, r + 1, C_FG, -1, "Time:  %d trading days left of %d", left > 0 ? left : 0, s->days);
    else gfx_textf(0, r + 1, C_FG, -1, "Time:  %d trading days", s->days);
    scn_restr_text(b, sizeof b);
    if (b[0]) gfx_textf(0, r + 2, C_ORANGE, -1, "Rules: %s", b);
    int ok = scn_progress(b, sizeof b);
    gfx_text(0, r + 4, b, s->state != SS_RUNNING ? C_FG : ok > 0 ? C_UP : C_DIM, -1);
    int need = s->invest ? s->invest : 75;
    if (s->restr & R_INVEST)
        gfx_textf(0, r + 6, s->warned ? C_DN : C_DIM, -1, "Invested now: %.0f%% (needs %d%% from day 6)", scn_invested() * 100, need);
    char m[24]; fmt_money(m, s->min_eq);
    gfx_textf(0, r + 5, C_DIM, -1, "Lowest net worth so far: %s", m);

    if (s->state == SS_RUNNING) {
        gfx_text(0, 22, "Space runs the clock. Esc back to the market.", C_DIM, -1);
        gfx_text(0, 23, "S: save this as one of your own.", C_DIM, -1);
        return;
    }
    int won = s->state == SS_WON;
    gfx_fill(0, ROWY(16) - 3, SCR_W, CH * 3 + 4, won ? C_UPBG : C_DNBG);
    const char *t = won ? "GOAL REACHED" : "GOAL MISSED";
    int x0 = (SCR_W - (int)strlen(t) * 12) / 2;
    for (int i = 0; t[i]; i++) gfx_char_scaled(x0 + i * 12, ROWY(16), t[i], 2, won ? C_UP : C_DN);
    if (!won) {
        if (s->why == WHY_TIME) gfx_text(1, 19, "Time ran out before the goal was met.", C_FG, -1);
        else if (s->why == WHY_FLOOR) gfx_text(1, 19, "Net worth fell below the floor.", C_FG, -1);
        else if (s->why == WHY_INVEST) gfx_textf(1, 19, C_FG, -1, "Under %d%% invested at two closes in a row.", need);
    }
    gfx_textf(1, 18, C_FG, -1, "Return %+.1f%%%s", s->final * 100, s->ranked ? "" : "  (unranked: admin commands used)");
    draw_keys(0, 21, "Ent:main menu.  Esc:keep playing this world");
    gfx_text(0, 22, "(free play, the result stays as it is).", C_DIM, -1);
    gfx_text(0, 23, "S: save this as one of your own.", C_DIM, -1);
}

int key_goal(int k) {
    if (G.scn.kind && (k == 's' || k == 'S')) { U.running = 0; editor_save_as(); return 1; }
    if (G.scn.kind && G.scn.state != SS_RUNNING && k == K_ENTER) {
        U.running = 0;
        if (CFG.save_on_menu && plat_fs_ready()) ui_save(0);
        U.screen = SCR_MENU;
        return 1;
    }
    return 0;
}

#ifdef PM_NATIVE
/* the scenario editor for an app that draws its own */
int scx_count(void) { return NUM_EF; }
void scx_open(const Custom *c, int is_file) {
    Custom n; if (!c) { custom_default(&n); c = &n; }
    editor_open(c, is_file, SCR_MENU);
    if (!is_file) {                                    /* a free name, so nothing has to be typed */
        for (int k = 1; k <= MAX_CUSTOM + 1; k++) { snprintf(ED.name, sizeof ED.name, "My scenario %d", k); ED.type = CT_SCEN; if (!custom_exists(&ED)) { ED.type = CT_CHAL; int e = custom_exists(&ED); ED.type = c->type; if (!e) break; } }
    }
}
int scx_row(int f, const char **label, char *val, int len, const char **hint) {
    if (f == F_DESC || f >= H_DONE || hidden(f)) return -2;
    *label = LABEL[f]; *hint = HINT[f]; val[0] = 0;
    if (is_header(f)) return 0;
    field_text(f, val, len);
    if (f >= F_NOSHORT && f <= F_NOFUT) return 2 + (val[0] == 'y');
    if (f == F_NAME) { *label = "Name"; *hint = ""; return 4; }
    if (f == F_SEED) *hint = "Same seed and settings, same world.";
    if (f == F_CASH || f == F_TARGET) *hint = "";
    return 1;
}
void scx_step(int f, int d) { change(f, d); }
const Custom *scx_def(void) { return &ED; }
int scx_save(void) { ed_confirm = 1; editor_save(); return !ed_dirty; }
#endif
