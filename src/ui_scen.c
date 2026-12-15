/* Scenarios & challenges: the picker on the main menu, and the goal screen
 * (F6 or `goal`) that shows progress and, at the end, the result. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

#define NSC_ROWS (NUM_SCEN + 2)          /* the scenarios, a random challenge, a challenge by code */

static void started(void) {
    U.have_game = 1;
    U.screen = SCR_GOAL; U.msel = U.mscroll = 0; U.cur = 0;
    U.running = 0; U.speed = CFG.speed; U.custom_ms = 0;
    ui_msg(C_HI, "Space starts the clock. F6 shows this goal again.");
}

void scen_open(void) {
    records_load();
    U.screen = SCR_SCEN;
    if (!U.scn_code[0]) snprintf(U.scn_code, sizeof U.scn_code, "%06lu", (unsigned long)scn_random_code());
}

void scr_scen(void) {
    gfx_rows(0, 1, C_BAR);
    gfx_text(0, 0, "SCENARIOS & CHALLENGES", C_HI, C_BAR);
    for (int i = 0; i < NSC_ROWS; i++) {
        int row = 2 + i, sel = U.scn_sel == i;
        if (sel) hl_row(row, C_SEL);
        if (i < NUM_SCEN) {
            gfx_textf(1, row, C_FG, -1, "%d. %s", i + 1, SCEN_NAME[i]);
            if (REC.sdone[i]) gfx_textf(30, row, C_UP, -1, "won x%u  best %+.0f%%", REC.sdone[i], REC.best[i]);
            else if (REC.stried[i]) gfx_textf(30, row, C_DIM, -1, "tried x%u", REC.stried[i]);
        } else if (i == NUM_SCEN) gfx_text(1, row, "Random challenge", C_CYAN, -1);
        else gfx_textf(1, row, C_CYAN, -1, "Challenge code  < %s >", U.scn_code);
    }
    int r = 3 + NSC_ROWS;
    gfx_rows(r, 1, C_PANEL);
    if (U.scn_sel < NUM_SCEN) {
        gfx_text(0, r, SCEN_NAME[U.scn_sel], C_HI, C_PANEL);
        for (int k = 0; k < 4; k++) gfx_text(0, r + 1 + k, SCEN_DESC[U.scn_sel][k], C_FG, -1);
        if (U.scn_sel == 2 && !CFG.f_short) gfx_text(0, r + 6, "Needs short selling: turn it on in Settings.", C_ORANGE, -1);
    } else {
        gfx_text(0, r, "Challenges", C_HI, C_PANEL);
        gfx_text(0, r + 1, "A goal, a time limit and sometimes a rule, all", C_FG, -1);
        gfx_text(0, r + 2, "picked by a six-digit code. Share the code and", C_FG, -1);
        gfx_text(0, r + 3, "everyone plays the same world and the same goal.", C_FG, -1);
        gfx_text(0, r + 4, "Type digits on the code line, or Left/Right.", C_DIM, -1);
    }
    gfx_textf(0, 20, C_DIM, -1, "Challenges won: %u of %u", REC.cwon, REC.cplayed);
    gfx_text(0, 21, "Admin commands make a result unranked:", C_DIM, -1);
    gfx_text(0, 22, "it is not counted in these records.", C_DIM, -1);
    if (!plat_fs_ready()) gfx_text(0, 23, "No SD card: records won't be kept.", C_ORANGE, -1);
    gfx_text(0, 25, "Up/Down, Enter to start. Esc back.", C_DIM, -1);
}

int key_scen(int k) {
    if (k == K_UP) { U.scn_sel = (U.scn_sel + NSC_ROWS - 1) % NSC_ROWS; return 1; }
    if (k == K_DOWN) { U.scn_sel = (U.scn_sel + 1) % NSC_ROWS; return 1; }
    if (k == K_ESC) { U.screen = SCR_MENU; return 1; }
    if (U.scn_sel == NUM_SCEN + 1) {
        int n = (int)strlen(U.scn_code);
        if (k >= '0' && k <= '9') {
            if (n >= 6) n = 0;                       /* typing starts a fresh code */
            U.scn_code[n] = (char)k; U.scn_code[n + 1] = 0; return 1;
        }
        if (k == K_BS && n > 0) { U.scn_code[n - 1] = 0; return 1; }
        if (k == K_LEFT || k == K_RIGHT) {
            long v = strtol(U.scn_code, NULL, 10) + (k == K_RIGHT ? 1 : -1);
            if (v < 100000) v = 999999;
            if (v > 999999) v = 100000;
            snprintf(U.scn_code, sizeof U.scn_code, "%06ld", v); return 1;
        }
    }
    if (k != K_ENTER) return 0;
    if (U.scn_sel < NUM_SCEN) {
        if (U.scn_sel == 2 && !CFG.f_short) { ui_msg(C_DN, "Turn on short selling in Settings first"); return 1; }
        cpu_boost(); scn_start(U.scn_sel);
    } else {
        uint32_t code = U.scn_sel == NUM_SCEN ? scn_random_code() : (uint32_t)strtoul(U.scn_code, NULL, 10);
        if (code < 100000 || code > 999999) { ui_msg(C_DN, "A code has six digits, 100000 to 999999"); return 1; }
        snprintf(U.scn_code, sizeof U.scn_code, "%06lu", (unsigned long)code);
        cpu_boost(); scn_challenge(code);
    }
    started();
    return 1;
}

/* ---- goal screen ---- */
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
    if (s->restr & R_INVEST)
        gfx_textf(0, r + 6, s->warned ? C_DN : C_DIM, -1, "Invested now: %.0f%% (needs 75%% from day 6)", scn_invested() * 100);
    char m[24]; fmt_money(m, s->min_eq);
    gfx_textf(0, r + 5, C_DIM, -1, "Lowest net worth so far: %s", m);

    if (s->state == SS_RUNNING) {
        gfx_text(0, 22, "Space runs the clock. Esc back to the market.", C_DIM, -1);
        return;
    }
    int won = s->state == SS_WON;
    gfx_fill(0, ROWY(16) - 3, SCR_W, CH * 3 + 4, won ? C_UPBG : C_DNBG);
    const char *t = won ? "GOAL REACHED" : "GOAL MISSED";
    int x0 = (SCR_W - (int)strlen(t) * 12) / 2;
    for (int i = 0; t[i]; i++) gfx_char_scaled(x0 + i * 12, ROWY(16), t[i], 2, won ? C_UP : C_DN);
    static const char *const WHY[] = { "", "Time ran out before the goal was met.",
        "Net worth fell below the floor.", "Under 75% invested at two closes in a row." };
    if (!won && s->why < 4) gfx_text(1, 19, WHY[s->why], C_FG, -1);
    gfx_textf(1, 18, C_FG, -1, "Return %+.1f%%%s", s->final * 100, s->ranked ? "" : "  (unranked: admin commands used)");
    gfx_text(0, 21, "Enter: main menu.  Esc: keep playing this world", C_DIM, -1);
    gfx_text(0, 22, "(free play, the result stays as it is).", C_DIM, -1);
}

int key_goal(int k) {
    if (G.scn.kind && G.scn.state != SS_RUNNING && k == K_ENTER) {
        U.running = 0;
        if (CFG.save_on_menu && plat_fs_ready()) ui_save(0);
        U.screen = SCR_MENU;
        return 1;
    }
    return 0;
}
