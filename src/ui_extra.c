/* Settings menu (main menu only), full-screen price chart, options chain. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "ui.h"


/* ================= settings ================= */
/* Every row is data: a heading, a choice (cycled with Left/Right) or an action. */
enum { A_NONE, A_SDCARD, A_DEFAULTS, A_BACK };
enum { V_ONOFF, V_LIST, V_NUM, V_FUNC, V_ACT, V_HEAD };
typedef struct {
    int kind; const char *label; int *v;
    const char *const *names; int n;      /* V_LIST */
    int lo, hi, step;                     /* V_NUM */
    const char *(*namef)(int);            /* V_FUNC */
    int act;
} SItem;

static const char *const L_AUTOSAVE[] = { "Off", "5 days", "10 days", "20 days", "50 days" };
static const char *const L_TABS[] = { "Top", "Bottom" };
static const char *const L_PANELS[] = { "Plain", "Boxed" };
static const char *const L_FEES[] = { "Percent", "None", "Flat 5 a trade" };
static const char *const L_VOL[] = { "Calm", "Normal", "Chaotic" };
static const char *const L_CASH[] = { "10,000", "25,000", "50,000", "100,000", "250,000", "1,000,000", "Custom" };
static const char *const L_DRIP[] = { "Off", "Stocks", "Bond funds", "Everything" };
static const char *const L_CHART[] = { "Standard", "Hollow up candles", "Colour-blind" };
static const char *const L_TAXW[] = { "On each sale", "Once a year" };
static const char *const L_MVIEW[] = { "Compact", "Prices", "Value", "Big text" };
static const char *const L_FONT[] = { "Spleen", "Tamzen", "Gohu", "Crisp" };
static const char *const L_TSIZE[] = { "Smallest", "Small", "Normal", "Large", "Largest" };
static const char *const L_NUMS[] = { "1,234,567.89", "1.23M" };
static const char *const L_PDEC[] = { "Auto", "0", "1", "2", "3", "4", "6" };
static const char *const L_DATE[] = { "Mon 3 Y1", "Day 45", "Hidden" };
static const char *const L_REP[] = { "Off", "Slow", "Normal", "Fast" };
static const char *const L_SIDE[] = { "Market", "Movers", "You", "Holdings", "Watchlist", "Crypto", "Economy", "Off" };
static const char *const L_CSV[] = { "Every day", "Every week", "Every month", "Only on save" };

#define HEAD(t)            { V_HEAD, t, 0, 0, 0, 0, 0, 0, 0, 0 }
#define ONF(t, f)          { V_ONOFF, t, &CFG.f, 0, 0, 0, 0, 0, 0, 0 }
#define LST(t, f, L)       { V_LIST, t, &CFG.f, L, (int)(sizeof L / sizeof L[0]), 0, 0, 0, 0, 0 }
#define NUM(t, f, lo, hi, st) { V_NUM, t, &CFG.f, 0, 0, lo, hi, st, 0, 0 }
#define FN(t, f, n, fn)    { V_FUNC, t, &CFG.f, 0, n, 0, 0, 0, fn, 0 }
#define ACT(t, a)          { V_ACT, t, 0, 0, 0, 0, 0, 0, 0, a }
static const SItem SITEMS[] = {
    HEAD("FEATURES  (change the game in progress too)"),
    ONF("Options trading", f_options), ONF("Crypto", f_crypto), ONF("Short selling & margin", f_short),
    ONF("Stop, trailing & TWAP orders", f_advorders), ONF("IPOs", f_ipo), ONF("Bankruptcies", f_bankrupt),
    ONF("Takeovers", f_takeover), ONF("Surprise news events", f_news), ONF("Explain big moves in news", explain), ONF("Earnings & dividends", f_earnings),
    ONF("AI broker leaderboard", f_leaders), ONF("Stock splits", f_splits), ONF("Bonds", f_bonds), ONF("Index funds (ETFs)", f_etfs), ONF("Rumours & insider tips", f_tips),
    ONF("Futures & currencies", f_futures), ONF("Roll futures at expiry", fut_roll),
    HEAD("RULES"),
    LST("Trading fees", fees, L_FEES), LST("Reinvest dividends", drip, L_DRIP), LST("Market volatility", volatility, L_VOL),
    HEAD("TAX"),
    ONF("Profit tax", f_tax), NUM("  Short-term rate %", tax_rate, 0, 90, 1), NUM("  Long-term rate %", tax_lt_rate, 0, 90, 1),
    NUM("  Long-term after days", tax_lt_days, 0, 2520, 21), LST("  Pay tax", tax_when, L_TAXW), ONF("  Tax dividends & interest", tax_income),
    HEAD("NEW GAMES"),
    LST("Starting cash", start_cash, L_CASH),
    NUM("  Custom amount", custom_cash, CUSTOM_CASH_MIN, CUSTOM_CASH_MAX, 0),
    NUM("Stocks", stocks, 0, MAX_STOCKS, 10), NUM("Crypto coins", coins, 0, MAX_COINS, 5),
    NUM("AI brokers", brokers, 0, MAX_BROKERS, 5),
    HEAD("SAVING"),
    LST("Autosave every", autosave, L_AUTOSAVE), ONF("Autosave on exit to menu", save_on_menu),
    ONF("Ask before overwriting", confirm_overwrite), NUM("Quick-save (F5) slot", quick_slot, 1, 8, 1),
    HEAD("TRADE JOURNAL  (CSV files in the save folder)"),
    ONF("Write a trade journal", csv_on), ONF("  Trades & fills", csv_trades), ONF("  Options trades", csv_options),
    ONF("  Daily net worth", csv_networth), ONF("  Dividends & events", csv_events),
    LST("  Write to disk", csv_every, L_CSV),
    HEAD("LOOK"),
    FN("Colour theme", theme, NUM_THEMES, theme_name), FN("Accent colour", accent, NUM_ACCENTS, accent_name),
    FN("Up/down colours", updown, NUM_UPDOWN, updown_name), LST("Text size", text_size, L_TSIZE), LST("Font", font, L_FONT), LST("Market list view", mview, L_MVIEW), ONF("Bold text", bold), LST("Chart colours", chart_pal, L_CHART),
    LST("Tab bar", tabs_bottom, L_TABS), LST("Panels", boxed, L_PANELS),
    HEAD("NUMBERS & DATES"),
    FN("Currency", currency, NUM_CURRENCIES, currency_name), LST("Big numbers", short_nums, L_NUMS),
    NUM("Money decimals", money_dec, 0, 2, 1), LST("Price decimals", price_dec, L_PDEC),
    LST("Date", date_fmt, L_DATE),
    HEAD("HEADER BAR"),
    ONF("Date", hdr_date), ONF("Clock speed", hdr_speed), ONF("Cash", hdr_cash), ONF("Equity", hdr_equity),
    ONF("Today's profit", hdr_daypl), ONF("Total return", hdr_return),
    HEAD("SOUND"),
    ONF("Sound", sound), NUM("Volume", volume, 1, 10, 1),
    ONF("Your trades", s_trade), ONF("Order fills", s_fill), ONF("Alerts & stops", s_alert),
    ONF("News on your holdings", s_news), ONF("Closing bell", s_bell), ONF("Bankruptcies", s_bankrupt),
    ONF("End-of-week tick", s_week), ONF("End-of-month tick", s_month), ONF("End-of-year tick", s_year),
    HEAD("CONTROLS"),
    { V_LIST, "Clock speed at start", &CFG.speed, SPEED_TXT, NSPEED, 0, 0, 0, 0, 0 }, ONF("Pause on alerts & stops", autopause),
    LST("Arrow key repeat", key_repeat, L_REP),
    HEAD("FILES"),
    ACT("Save files...", A_SDCARD), ACT("Restore defaults", A_DEFAULTS), ACT("Save settings & back", A_BACK),
    /* only where the screen has room for them: keep these three last */
    HEAD("SIDE PANELS  (the screen's margins)"),
    LST("Left panel", side_left, L_SIDE), LST("Right panel", side_right, L_SIDE),
};
#define NSI_ALL (int)(sizeof SITEMS / sizeof SITEMS[0])
#define NSI (plat_side_panels ? NSI_ALL : NSI_ALL - 3)
#define SET_ROWS 20

static void item_val(const SItem *it, char *val) {
    val[0] = 0;
    int v = it->v ? *it->v : 0;
    switch (it->kind) {
        case V_ONOFF:
            strcpy(val, v ? "On" : "Off");
            if (it->v == &CFG.cpu_dynamic && v) sprintf(val + 2, " (now %d MHz)", plat_cpu_mhz());
            break;
        case V_LIST:
            strcpy(val, it->names[v]);
            if (it->v == &CFG.cpu_speed && plat_cpu_mhz() != CPU_MHZ[v]) sprintf(val + strlen(val), " (now %d)", plat_cpu_mhz());
            break;
        case V_FUNC:  strcpy(val, it->namef(v)); break;
        case V_NUM:
            if (it->v == &CFG.custom_cash) { fmt_money(val, v); if (CFG.start_cash != CASH_CUSTOM) strcat(val, " (unused)"); }
            else if (it->v == &CFG.volume) { for (int i = 0; i < 10; i++) val[i] = i < v ? '#' : '.'; val[10] = 0; }
            else if (it->hi > 9) sprintf(val, "%d (max %d)", v, it->hi);
            else sprintf(val, "%d", v);
            break;
        case V_ACT:
            if (it->act == A_SDCARD) strcpy(val, plat_fs_ready() ? "Ready" : "Not writable");
            break;
    }
}

static void change_item(const SItem *it, int d) {
    int *v = it->v;
    switch (it->kind) {
        case V_ONOFF: *v ^= 1; break;
        case V_LIST:  *v = (*v + d + it->n) % it->n; break;
        case V_FUNC:  *v = (*v + d + it->n) % it->n; break;
        case V_NUM:   if (v == &CFG.custom_cash) { *v = cash_step(*v, d); break; }
                      *v += d * it->step; if (*v < it->lo) *v = it->lo; if (*v > it->hi) *v = it->hi; break;
        default: return;
    }
    settings_apply();
    if (v == &CFG.sound && CFG.sound) game_sfx(SFX_BUY);
    if (v == &CFG.volume && CFG.sound) plat_tone(1000, 80, CFG.volume);
    if (CFG.sound && *v) {
        if (v == &CFG.s_trade) game_sfx(SFX_BUY);
        if (v == &CFG.s_fill) game_sfx(SFX_FILL);
        if (v == &CFG.s_alert) game_sfx(SFX_ALERT);
        if (v == &CFG.s_news) game_sfx(SFX_NEWS);
        if (v == &CFG.s_bell) game_sfx(SFX_BELL);
        if (v == &CFG.s_bankrupt) game_sfx(SFX_BANKRUPT);
        if (v == &CFG.s_week) game_sfx(SFX_WEEK);
        if (v == &CFG.s_month) game_sfx(SFX_MONTH);
        if (v == &CFG.s_year) game_sfx(SFX_YEAR);
    }
    features_changed();
}
static void scr_sdcard(void) {
    ui_title("SAVE FILES", NULL, 0);
    char info[64];
    int ok = plat_fs_info(info, sizeof info);
    gfx_text(0, 2, info, ok ? C_UP : C_DN, -1);
    gfx_text(0, 3, "Files live in the PicoMarket folder next to the program.", C_DIM, -1);
    gfx_rows(5, 1, C_PANEL);
    gfx_text(0, 5, " FILE           DAY    EQUITY", C_DIM, C_PANEL);
    for (int s = 0; s < NUM_SAVE_SLOTS; s++) {
        int row = 6 + s, sel = U.set_sd_sel == s, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        int32_t d = 0; double e = 0; uint32_t sd = 0;
        gfx_text(1, row, slot_file(s), C_FG, bg);
        if (ok && slot_info(s, &d, &e, &sd)) {
            char m[24]; fmt_money(m, e);
            gfx_textf(16, row, C_FG, bg, "%-6ld %s", (long)d + 1, m);
        } else gfx_text(16, row, "-", C_DIM, bg);
    }
    gfx_text(1, 6 + NUM_SAVE_SLOTS, "settings.config", C_FG, -1);
    gfx_text(16, 6 + NUM_SAVE_SLOTS, "game settings", C_DIM, -1);
    if (U.confirm_slot >= 0) gfx_textf(0, 18, C_ORANGE, -1, "Press D again to delete %s", slot_file(U.confirm_slot));
    if (!ok) {
        gfx_text(0, 18, "The save folder can't be written. Press R to retry.", C_ORANGE, -1);
        gfx_text(0, 19, "Saving needs that folder; the game still plays.", C_DIM, -1);
    }
    gfx_text(0, 21, "Saves are plain text: you can read them on a PC.", C_DIM, -1);
    gfx_text(0, 22, "Edited saves still load, with a warning.", C_DIM, -1);
    draw_keys(0, 25, "Up/Dn D:delete R:rescan Esc:back");
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, 24, U.msg, U.msg_col, -1);
}

static int key_sdcard(int k) {
    if (k == K_UP) { if (U.set_sd_sel > 0) U.set_sd_sel--; U.confirm_slot = -1; return 1; }
    if (k == K_DOWN) { if (U.set_sd_sel < NUM_SAVE_SLOTS - 1) U.set_sd_sel++; U.confirm_slot = -1; return 1; }
    if (k == K_ESC || k == K_BS) { U.set_sd = 0; U.confirm_slot = -1; return 1; }
    if (k == 'r' || k == 'R') {
        plat_fs_rescan();
        ui_msg(plat_fs_ready() ? C_UP : C_DN, plat_fs_ready() ? "Save folder ready" : "Save folder not writable");
        return 1;
    }
    if (k == 'd' || k == 'D') {
        if (U.confirm_slot != U.set_sd_sel) { U.confirm_slot = U.set_sd_sel; return 1; }
        int ok = delete_save(U.set_sd_sel);
        ui_msg(ok ? C_UP : C_DN, ok ? "Deleted %s" : "Could not delete %s", slot_file(U.set_sd_sel));
        U.confirm_slot = -1;
        return 1;
    }
    return 0;
}

/* ---- settings on a big screen: every setting at once, in columns ---- */
static void set_click(int id) {
    if (id == U.set_sel) key_settings(K_ENTER);    /* a second click changes it, like Enter */
    else { U.set_sel = id; U.set_confirm = 0; }
}
static void scr_settings_wide(void) {
    ui_title("SETTINGS", plat_fs_ready() ? "saved next to the program" : "not saved: no folder", plat_fs_ready() ? C_LIGHT : C_ORANGE);
    if (SITEMS[U.set_sel].kind == V_HEAD) U.set_sel++;
    int top = 2, bot = ROWS - 4;               /* item rows top..bot-1 */
    int ncol = COLS >= 150 ? 3 : 2, cw = COLS / ncol;
    int col = 0, row = top;
    for (int li = 0; li < NSI; li++) {
        const SItem *it = &SITEMS[li];
        if (it->kind == V_HEAD) {
            /* a section that won't fit what is left of the column starts the next one */
            int len = 1; while (li + len < NSI && SITEMS[li + len].kind != V_HEAD) len++;
            if (row > top && row + 1 + len > bot && len + 1 <= bot - top) { col++; row = top; }
            if (row > top) row++;              /* a gap above each section */
            if (col >= ncol) break;
            int c0 = col * cw;
            int n = gfx_text(c0 + 1, row, it->label, C_CYAN, -1);
            if (n + 2 < cw - 1) gfx_fill((c0 + n + 2) * CW, ROWY(row) + CH / 2, (cw - n - 4) * CW, 1, C_DARK);
            row++;
            continue;
        }
        if (row >= bot) { col++; row = top; }
        if (col >= ncol) break;
        int c0 = col * cw, sel = li == U.set_sel, bg = sel ? C_SEL : -1;
        if (sel) { gfx_fill(c0 * CW, ROWY(row), (cw - 1) * CW, CH, C_SEL); gfx_fill(c0 * CW, ROWY(row), 2, CH, C_HI); }
        char val[40];
        item_val(it, val);
        const char *label = it->label;
        if (it->act == A_DEFAULTS && U.set_confirm) label = "Press Enter again to reset";
        gfx_textf(c0 + 2, row, it->act == A_BACK ? C_UP : C_FG, bg, "%.*s", cw - 16, label);
        if (val[0]) {
            int vl = (int)strlen(val) + 4, vc = c0 + cw - 2 - vl;
            if (vc < c0 + 2 + (int)strlen(label) + 1) vc = c0 + 2 + (int)strlen(label) + 1;
            gfx_textf(vc, row, sel ? C_HI : C_LIGHT, bg, sel && it->kind != V_ACT ? "< %s >" : "  %s", val);
        }
        ui_hit(c0, row, cw - 1, li, set_click);
        row++;
    }
    for (int c = 1; c < ncol; c++) gfx_fill(c * cw * CW - 4, ROWY(top), 1, ROWY(bot) - ROWY(top), C_DARK);
    /* a sample, so colour and number changes show at once */
    int sr = ROWS - 3;
    gfx_rows(sr, 1, C_PANEL);
    char m[24], p[16], d[32], q[16]; fmt_money(m, 1234567.891); fmt_price(p, 42.4242f); fmt_date(d, 45, -1); fmt_pct(q, 12.345f);
    gfx_text(1, sr, "SAMPLE", C_DIM, C_PANEL);
    gfx_text(9, sr, m, C_FG, C_PANEL);
    gfx_text(24, sr, p, C_LIGHT, C_PANEL);
    gfx_text(33, sr, "+2.41%", C_UP, C_PANEL);
    gfx_text(41, sr, "-1.07%", C_DN, C_PANEL);
    gfx_text(49, sr, q, C_UP, C_PANEL);
    gfx_text(59, sr, "NOVA", C_HI, C_PANEL);
    gfx_text(65, sr, d, C_DIM, C_PANEL);
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, ROWS - 2, U.msg, U.msg_col, -1);
    draw_keys(0, ROWS - 1, "Up/Dn:pick </>:change Ent:change PgUp/PgDn:section Esc:save  Click:pick, again:change");
}

void scr_settings(void) {
    if (U.set_sd) { scr_sdcard(); return; }
    if (WIDE && ROWS >= 30) { scr_settings_wide(); return; }
    ui_title("SETTINGS", plat_fs_ready() ? "saved next to the program" : "can't save settings", plat_fs_ready() ? C_LIGHT : C_ORANGE);
    if (SITEMS[U.set_sel].kind == V_HEAD) U.set_sel++;
    int cur = U.set_sel;
    if (cur < U.set_scroll + 1) U.set_scroll = cur - 1 < 0 ? 0 : cur - 1;
    if (cur >= U.set_scroll + SET_ROWS) U.set_scroll = cur - SET_ROWS + 1;
    for (int r = 0; r < SET_ROWS && U.set_scroll + r < NSI; r++) {
        int li = U.set_scroll + r, row = 2 + r;
        const SItem *it = &SITEMS[li];
        if (it->kind == V_HEAD) {   /* a section: its name, then a hairline to the edge */
            int n = gfx_text(0, row, it->label, C_CYAN, -1);
            if (n + 1 < COLS - 1) gfx_fill((n + 1) * CW, ROWY(row) + CH / 2, SCR_W - 6 - (n + 1) * CW, 1, C_DARK);
            continue;
        }
        int sel = li == U.set_sel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        char val[40];
        item_val(it, val);
        const char *label = it->label;
        if (it->act == A_DEFAULTS && U.set_confirm) label = "Press Enter again to reset";
        gfx_text(2, row, label, it->act == A_BACK ? C_UP : C_FG, bg);
        int vc = 52 - (int)strlen(val) - 4;          /* long values move left to fit */
        if (vc > 30) vc = 30;
        if (val[0]) gfx_textf(vc, row, sel ? C_HI : C_LIGHT, bg, sel && it->kind != V_ACT ? "< %s >" : "  %s", val);
    }
    /* scroll bar */
    int th = SET_ROWS * SET_ROWS / NSI, ty = U.set_scroll * (SET_ROWS - th) / (NSI - SET_ROWS > 0 ? NSI - SET_ROWS : 1);
    gfx_fill(SCR_W - 3, ROWY(2), 2, SET_ROWS * CH, C_DARK);
    gfx_fill(SCR_W - 3, ROWY(2) + ty * CH, 2, th * CH, C_DIM);
    /* a small sample so colour and number changes are visible at once */
    gfx_rows(23, 1, C_PANEL);
    char m[24], p[16], d[32]; fmt_money(m, 1234567.891); fmt_price(p, 42.4242f); fmt_date(d, 45, -1);
    gfx_textf(0, 23, C_FG, C_PANEL, " %s", m);
    gfx_text(15, 23, p, C_LIGHT, C_PANEL);
    gfx_text(24, 23, "+2.41%", C_UP, C_PANEL);
    gfx_text(31, 23, "-1.07%", C_DN, C_PANEL);
    gfx_text(38, 23, "NOVA", C_HI, C_PANEL);
    gfx_text(43, 23, d, C_DIM, C_PANEL);
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, 24, U.msg, U.msg_col, -1);
    draw_keys(0, 25, "Up/Dn:pick </>:change PgUp/PgDn Esc:save");
}

static void leave_settings(void) {
    settings_apply();
    if (settings_save()) ui_msg(C_UP, "Settings saved");
    else ui_msg(C_ORANGE, "Could not save settings: they last until you quit");
    U.screen = SCR_MENU;
}

static void set_move(int d) {
    do U.set_sel = (U.set_sel + d + NSI) % NSI; while (SITEMS[U.set_sel].kind == V_HEAD);
    U.set_confirm = 0;
}

int key_settings(int k) {
    if (U.set_sd) return key_sdcard(k);
    if (k == K_UP) { set_move(-1); return 1; }
    if (k == K_DOWN) { set_move(1); return 1; }
    if (k == K_PGUP || k == K_PGDN) {
        int d = k == K_PGUP ? -1 : 1;
        do U.set_sel += d; while (U.set_sel > 0 && U.set_sel < NSI - 1 && SITEMS[U.set_sel].kind != V_HEAD);
        if (U.set_sel < 0) U.set_sel = 0;
        if (U.set_sel > NSI - 1) U.set_sel = NSI - 1;
        if (SITEMS[U.set_sel].kind == V_HEAD) set_move(1);
        return 1;
    }
    if (k == K_ESC) { leave_settings(); return 1; }
    const SItem *it = &SITEMS[U.set_sel];
    int d = k == K_RIGHT ? 1 : k == K_LEFT ? -1 : 0;
    if (k == K_ENTER && it->kind != V_ACT) d = 1;
    if (it->v == &CFG.custom_cash && ((k >= '0' && k <= '9') || k == K_BS)) {   /* type the amount */
        long long v = k == K_BS ? CFG.custom_cash / 10 : (long long)CFG.custom_cash * 10 + (k - '0');
        if (v > CUSTOM_CASH_MAX) v = CUSTOM_CASH_MAX;
        CFG.custom_cash = (int)v; CFG.start_cash = CASH_CUSTOM;   /* clamped to the minimum on leaving */
        return 1;
    }
    if (d && it->kind != V_ACT) { change_item(it, d); if (it->v == &CFG.custom_cash) CFG.start_cash = CASH_CUSTOM; return 1; }
    if (k == K_ENTER) {
        if (it->act == A_SDCARD) { U.set_sd = 1; U.set_sd_sel = 0; U.confirm_slot = -1; }
        else if (it->act == A_DEFAULTS) {
            if (!U.set_confirm) { U.set_confirm = 1; return 1; }
            settings_defaults(); settings_apply(); features_changed(); U.set_confirm = 0;
            ui_msg(C_UP, "Defaults restored");
        } else if (it->act == A_BACK) leave_settings();
        return 1;
    }
    return 0;
}

/* ================= full-screen chart ================= */
static const int CH_RANGES[] = { 30, 90, 180, 365 };

/* close `back` bars ago; 0 = live */
static float close_back(int ai, int back) {
    if (back == 0) return G.a[ai].price;
    return bar_close(&G.a[ai], (G.hist_pos - back + HIST * 4) % HIST);
}
static float vol_back(int ai, int back) {
    if (back == 0) return G.a[ai].vol_today;
    return bar_vol(&G.a[ai], (G.hist_pos - back + HIST * 4) % HIST);
}
static float ma_at(int ai, int back, int len) {
    if (back + len - 1 > bars_available(ai)) return 0;
    double s = 0;
    for (int k = 0; k < len; k++) s += close_back(ai, back + k);
    return (float)(s / len);
}

/* a bar by days back: 0 = today's live bar */
static void cbar(int ai, int back, float *o, float *h, float *l, float *c) {
    const Asset *a = &G.a[ai];
    if (back <= 0) { *o = a->open; *h = a->hi; *l = a->lo; *c = a->price; return; }
    int idx = (G.hist_pos - back + HIST * 4) % HIST;
    *o = bar_open(a, idx); *h = bar_hi(a, idx); *l = bar_lo(a, idx); *c = bar_close(a, idx);
}
static struct { int x, y, w, h, n, off, ai; } cplot;   /* the big chart's plot, for the mouse */
int chart_export_png(void) {
    if (cplot.n < 2) { ui_msg(C_DN, "Nothing to export yet"); return 0; }
    char name[48];
    const Asset *a = &G.a[cplot.ai];
    snprintf(name, sizeof name, "chart-%s-day%ld.png", a->tk, (long)G.day + 1);
    /* the whole chart: the title row, the price and volume panes and the day's numbers */
    int y0 = ROWY(2), y1 = ROWY(R_END);
    int ok = gfx_png(name, 0, y0, SCR_W, y1 - y0, 2);
    ui_msg(ok ? C_UP : C_DN, ok ? "Saved %s in the save folder" : "Could not write %s", name);
    return ok;
}
int chart_mouse_in(int x, int y) {
    return U.screen == SCR_CHART && cplot.n >= 2 && x >= cplot.x && x < cplot.x + cplot.w && y >= cplot.y && y < cplot.y + cplot.h;
}
static int back_at(int px) {   /* days back from today under a pixel column */
    int k = (px - cplot.x) * cplot.n / cplot.w;
    if (k < 0) k = 0;
    if (k > cplot.n - 1) k = cplot.n - 1;
    return cplot.n - 1 - k + cplot.off;
}
void chart_mouse_wheel(int up) {
    int avail = bars_available(cplot.ai), span = cplot.n - 1, pivot = back_at(ui_mx);
    int ns = up ? span * 3 / 4 : span * 4 / 3 + 1;
    if (ns < 10) ns = 10;
    if (ns >= avail) { U.ch_span = 0; U.ch_off = 0; return; }   /* all of it: back to the ranges */
    /* keep the day under the mouse where it is */
    double f = (double)(ui_mx - cplot.x) / cplot.w;
    int off = pivot - (int)((1 - f) * ns + 0.5);
    if (off < 0) off = 0;
    if (off + ns > avail) off = avail - ns;
    U.ch_span = ns; U.ch_off = off;
}
void chart_mouse_drag(int x0, int x1) {
    int b0 = back_at(x0), b1 = back_at(x1);
    int lo = b0 < b1 ? b0 : b1, hi = b0 < b1 ? b1 : b0;
    if (hi - lo < 5) return;
    U.ch_span = hi - lo; U.ch_off = lo; U.ch_cursor = 0;
}

void scr_chart(void) {
    int ai = U.cur;
    const Asset *a = &G.a[ai];
    char b1[24], b2[24];
    int avail = bars_available(ai);
    int off = U.ch_span ? U.ch_off : 0;        /* a mouse zoom ends this many days back */
    if (off > avail - 2) off = avail - 2 > 0 ? avail - 2 : 0;
    int n = U.ch_span ? U.ch_span : CH_RANGES[U.ch_range];
    if (n > avail - off) n = avail - off;
    if (n < 1) n = 1;
    n += 1;                                    /* plus the bar at the right edge */
    if (U.ch_cursor > n - 1) U.ch_cursor = n - 1;
    if (U.ch_cursor < 0) U.ch_cursor = 0;

    float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
    fmt_price(b1, a->price); fmt_pct(b2, dc);
    gfx_text(0, 2, a->tk, a->crypto ? C_CYAN : C_HI, -1);
    gfx_textf(6, 2, C_FG, -1, "%.20s", a->name);
    gfx_text(28, 2, b1, C_FG, -1);
    gfx_text(29 + (int)strlen(b1), 2, b2, pct_color(dc), -1);
    if (U.ch_span) gfx_textf(COLS - 32, 2, C_HI, -1, "zoom %dd, %dd back  Esc: reset", n - 1, off);
    else if (n - 1 >= 365) gfx_text(COLS - 7, 2, " 1y", C_DIM, -1); else gfx_textf(COLS - 7, 2, C_DIM, -1, "%3dd", n - 1);

    /* price on top, volume under it, three lines of the day under the cursor */
    int ib = R_END - 3;                        /* the info lines: 21 on the PicoCalc */
    int vrows = (ib - 3) / 6; if (vrows < 3) vrows = 3;
    int x = 0, y = ROWY(3), w = SCR_W, h = (ib - 3 - vrows) * CH - 2;
    int vy = ROWY(ib - vrows), vh = vrows * CH - 2;
    gfx_fill(x, y, w, h, C_PANEL);
    gfx_fill(x, vy, w, vh, C_PANEL);
    cplot.x = x + 2; cplot.y = y; cplot.w = w - 4; cplot.h = vy + vh - y; cplot.n = n; cplot.off = off; cplot.ai = ai;
    /* the mouse over the chart moves the cursor to its day */
    if (n >= 2 && ui_hover(x, y, w, vy + vh - y) && ui_mx >= x + 2) {
        int k = (ui_mx - x - 2) * n / (w - 4);
        if (k > n - 1) k = n - 1;
        U.ch_cursor = n - 1 - k;
    }
    if (CFG.boxed) { gfx_box(x, y, w, h, C_DARK); gfx_box(x, vy, w, vh, C_DARK); }
    if (n < 2) { gfx_text_px(8, y + 8, "New listing: the chart fills in day by day.", C_DIM, -1); }
    else {
        float lo = 1e30f, hi = -1e30f, vmax = 1e-9f;
        for (int k = 0; k < n; k++) {
            float o, hh, ll, c; cbar(ai, n - 1 - k + off, &o, &hh, &ll, &c);
            if (ll < lo) lo = ll;
            if (hh > hi) hi = hh;
            float v = vol_back(ai, n - 1 - k + off); if (v > vmax) vmax = v;
        }
        if (hi <= lo) { hi = lo * 1.01f + 1e-6f; lo *= 0.99f; }
        float pad = (hi - lo) * 0.05f; hi += pad; lo -= pad;
#define YP(v) (y + 1 + (int)((hi - (v)) / (hi - lo) * (h - 3)))
        for (int g = 1; g < 5; g++) gfx_fill(x, y + h * g / 5, w, 1, C_DARK);
        int plot_w = w - 4;
        int candles = U.candles && plot_w / n >= 3;
        int lastx = -1, lasty = 0;
        int ma_len[2] = { 20, 50 }, ma_col[2] = { C_HI, CFG.chart_pal == 2 ? C_LIGHT : C_MAG };
        int mpx[2] = { -1, -1 }, mpy[2] = { 0, 0 };
        for (int k = 0; k < n; k++) {
            float o, hh, ll, c; cbar(ai, n - 1 - k + off, &o, &hh, &ll, &c);
            int x0 = x + 2 + (int)((long)k * plot_w / n);
            int x1 = x + 2 + (int)((long)(k + 1) * plot_w / n) - 1;
            int cx = (x0 + x1) / 2;
            int col = c >= o ? C_UP : C_DN;
            if (k == n - 1 - U.ch_cursor)
                for (int yy = y + 1; yy < vy + vh - 1; yy += 3) gfx_pixel(cx, yy, C_LIGHT);
            if (candles) {
                gfx_line(cx, YP(hh), cx, YP(ll), col);
                int yo = YP(o), yc = YP(c), t = yo < yc ? yo : yc, b = yo < yc ? yc : yo;
                int bw = x1 - x0 - 1; if (bw < 1) bw = 1;
                if (CFG.chart_pal && c >= o && bw >= 3 && b - t >= 2) {   /* hollow up candle: shape, not only colour */
                    gfx_fill(x0 + 1, t, bw, 1, col); gfx_fill(x0 + 1, b, bw, 1, col);
                    gfx_fill(x0 + 1, t, 1, b - t + 1, col); gfx_fill(x0 + bw, t, 1, b - t + 1, col);
                    gfx_fill(x0 + 2, t + 1, bw - 2, b - t - 1, C_BG);
                } else gfx_fill(x0 + 1, t, bw, b - t + 1, col);
            } else {
                int cy = YP(c);
                if (lastx >= 0) gfx_line(lastx, lasty, cx, cy, C_CYAN);
                lastx = cx; lasty = cy;
            }
            /* volume */
            float v = vol_back(ai, n - 1 - k + off);
            int vhgt = (int)(v / vmax * (vh - 3));
            if (vhgt > 0) gfx_fill(x0 + (x1 - x0 > 2), vy + vh - 1 - vhgt, x1 - x0 > 2 ? x1 - x0 - 1 : 1, vhgt, col == C_UP ? C_UPBG : C_DNBG);
            if (vhgt > 0 && x1 - x0 <= 2) gfx_pixel(cx, vy + vh - 1 - vhgt, col);
            /* moving averages */
            if (U.ch_ma) for (int m = 0; m < 2; m++) {
                float mv = ma_at(ai, n - 1 - k + off, ma_len[m]);
                if (mv <= 0 || mv < lo || mv > hi) { mpx[m] = -1; continue; }
                int my = YP(mv);
                if (mpx[m] >= 0) gfx_line(mpx[m], mpy[m], cx, my, ma_col[m]);
                mpx[m] = cx; mpy[m] = my;
            }
        }
        fmt_price(b1, hi - pad); fmt_price(b2, lo + pad);
        gfx_text_px(x + 3, y + 2, b1, C_DIM, -1);
        gfx_text_px(x + 3, y + h - CH - 1, b2, C_DIM, -1);
        gfx_text_px(x + 3, vy + 1, "vol", C_DIM, -1);
        /* a drag in progress: the span it will zoom to */
        if (ui_drag_x0 >= 0 && ui_mx >= 0) {
            int a0 = ui_drag_x0 < ui_mx ? ui_drag_x0 : ui_mx, a1 = ui_drag_x0 < ui_mx ? ui_mx : ui_drag_x0;
            if (a0 < x + 2) a0 = x + 2;
            if (a1 > x + w - 2) a1 = x + w - 2;
            for (int yy = y + 1; yy < vy + vh - 1; yy += 2) for (int xx = a0 + ((yy / 2) & 1); xx < a1; xx += 2) gfx_pixel(xx, yy, C_HI);
            gfx_fill(a0, y + 1, 1, vy + vh - y - 2, C_HI); gfx_fill(a1, y + 1, 1, vy + vh - y - 2, C_HI);
        }
#undef YP
    }

    /* cursor readout */
    int back = U.ch_cursor + off;
    if (n >= 2) {
        float o, hh, ll, c; cbar(ai, back, &o, &hh, &ll, &c);
        char d[24];
        if (back == 0) strcpy(d, "Today"); else fmt_date(d, G.day - back, -1);
        float prev = close_back(ai, back + 1);
        float ch = prev > 0 && back + 1 <= avail ? c / prev - 1 : 0;
        char so[16], sh[16], sl[16], sc[16], pc[12], vq[16];
        fmt_price(so, o); fmt_price(sh, hh); fmt_price(sl, ll); fmt_price(sc, c); fmt_pct(pc, ch);
        fmt_qty(vq, a, vol_back(ai, back));
        gfx_textf(0, ib, C_FG, -1, "%-12s O %s H %s L %s", d, so, sh, sl);
        gfx_textf(0, ib + 1, C_FG, -1, "Close %s", sc);
        gfx_text(7 + (int)strlen(sc), ib + 1, pc, pct_color(ch), -1);
        gfx_textf(26, ib + 1, C_DIM, -1, "Vol %s", vq);
        if (U.ch_ma) {
            float m20 = ma_at(ai, back, 20), m50 = ma_at(ai, back, 50);
            char s20[16] = "-", s50[16] = "-";
            if (m20 > 0) fmt_price(s20, m20);
            if (m50 > 0) fmt_price(s50, m50);
            gfx_textf(0, ib + 2, C_HI, -1, "MA20 %s", s20);
            gfx_textf(18, ib + 2, C_MAG, -1, "MA50 %s", s50);
        }
    }
}

int key_chart(int k) {
    int side;
    if (k == K_LEFT || k == ',') { U.ch_cursor++; return 1; }
    if (k == K_RIGHT || k == '.') { if (U.ch_cursor > 0) U.ch_cursor--; return 1; }
    if (k == K_PGUP) { U.ch_cursor += 10; return 1; }
    if (k == K_PGDN) { U.ch_cursor -= 10; if (U.ch_cursor < 0) U.ch_cursor = 0; return 1; }
    if (k == K_HOME) { U.ch_cursor = 9999; return 1; }
    if (k == K_END) { U.ch_cursor = 0; return 1; }
    if (k == '[') { U.ch_span = U.ch_off = 0; if (U.ch_range > 0) U.ch_range--; return 1; }
    if (k == ']') { U.ch_span = U.ch_off = 0; if (U.ch_range < 3) U.ch_range++; return 1; }
    if (k == 'p' || k == 'P') { chart_export_png(); return 1; }
    if (k == K_ESC && U.ch_span) { U.ch_span = U.ch_off = 0; return 1; }
    if (k == 'v' || k == 'V') { U.candles = !U.candles; return 1; }
    if (k == 'm' || k == 'M') { U.ch_ma = !U.ch_ma; return 1; }
    if (k == K_UP) { step_asset(-1, 0); U.ch_span = U.ch_off = 0; return 1; }
    if (k == K_DOWN) { step_asset(1, 0); U.ch_span = U.ch_off = 0; return 1; }
    if (k == K_ESC || k == 'g' || k == 'G' || k == K_BS) { U.screen = SCR_ASSET; return 1; }
    (void)side;
    return 0;
}

/* ================= options chain ================= */
#define OPT_ROWS 7

void scr_options(void) {
    int ai = U.cur;
    const Asset *a = &G.a[ai];
    char b1[24], b2[24], b3[24];
    gfx_text(0, 2, "OPTIONS", C_HI, -1);
    gfx_text(8, 2, a->tk, C_HI, -1);
    fmt_price(b1, a->price);
    gfx_textf(14, 2, C_FG, -1, "%s  vol %.0f%%", b1, a->vol * 100);
    if (!is_stock(a) || a->delisted) { gfx_text(0, 4, "Options trade on listed stocks only.", C_DIM, -1); return; }
    int exp = opt_expiry(U.op_exp);
    int left = exp - G.day;
    char ed[20]; fmt_date(ed, exp, -1);
    gfx_textf(0, 3, C_FG, -1, "Expiry < %s > %d day%s left", ed, left, left == 1 ? "" : "s");
    gfx_textf(40, 3, C_DIM, -1, "1 = %d sh", OPT_MULT);

    gfx_rows(4, 1, C_PANEL);
    gfx_text(0, 4, "   CALLS  bid    ask  |  STRIKE  |  bid    ask PUTS", C_DIM, C_PANEL);
    for (int r = 0; r < OPT_ROWS; r++) {
        int row = 5 + r;
        float k = opt_strike(ai, r - OPT_ROWS / 2);
        int itm_c = a->price > k, itm_p = a->price < k;
        float cb = opt_bid(ai, 1, k, exp), ca = opt_ask(ai, 1, k, exp);
        float pb = opt_bid(ai, 0, k, exp), pa = opt_ask(ai, 0, k, exp);
        if (itm_c) gfx_fill(0, ROWY(row), 22 * CW, CH, C_UPBG);
        if (itm_p) gfx_fill(33 * CW, ROWY(row), 20 * CW, CH, C_DNBG);
        int selc = U.op_row == r && !U.op_put, selp = U.op_row == r && U.op_put;
        if (selc) gfx_fill(0, ROWY(row), 22 * CW, CH, C_SEL);
        if (selp) gfx_fill(33 * CW, ROWY(row), 20 * CW, CH, C_SEL);
        gfx_textf(8, row, C_FG, -1, "%6.2f %6.2f", cb, ca);
        gfx_text(22, row, "|", C_DARK, -1);
        gfx_textf(23, row, C_HI, -1, k >= 1000 ? "%8.0f" : "%8.2f", k);
        gfx_text(33, row, "|", C_DARK, -1);
        gfx_textf(35, row, C_FG, -1, "%6.2f %6.2f", pb, pa);
    }
    /* selected contract */
    float k = opt_strike(ai, U.op_row - OPT_ROWS / 2);
    int call = !U.op_put;
    float ask = opt_ask(ai, call, k, exp), th = opt_theo(ai, call, k, exp), dl = opt_delta(ai, call, k, exp);
    double cost = (double)ask * U.op_qty * OPT_MULT + opt_fee((float)U.op_qty);
    fmt_price(b1, k); fmt_money(b2, cost); fmt_price(b3, call ? k + ask : k - ask);
    gfx_rows(13, 1, C_PANEL);
    gfx_textf(0, 13, call ? C_UP : C_DN, C_PANEL, " %s %s %s", a->tk, b1, call ? "CALL" : "PUT");
    gfx_textf(18, 13, C_FG, C_PANEL, "x%d = %s", U.op_qty, b2);
    gfx_textf(0, 14, C_DIM, -1, "Break-even %s  Delta %+.2f  Theo %.2f", b3, dl, th);
    char fc[24]; fmt_money(fc, free_cash(0));
    if (U.op_entry) {
        gfx_rows(15, 1, C_SEL);
        gfx_textf(0, 15, C_HI, C_SEL, " Contracts: %d_", U.op_qty);
        draw_keys(18, 15, "+-:how many  Ent:buys  Esc:cancels");
    } else { draw_keys(0, 15, "Ent:pick how many and buy."); gfx_textf(28, 15, C_DIM, -1, "Free cash %s", fc); }
    gfx_text(0, 16, call ? "Pays if the price ends above the strike." : "Pays if the price ends below the strike.", C_DIM, -1);

    /* holdings on this stock */
    gfx_rows(18, 1, C_PANEL);
    gfx_text(0, 18, " YOUR OPTIONS ON THIS STOCK       qty   paid    bid", C_DIM, C_PANEL);
    int row = 19;
    if (WIDE) {   /* the stock itself beside the chain */
        gfx_fill(55 * CW, ROWY(2), 1, ROWY(R_END) - ROWY(2) - 2, C_DARK);
        detail_pane(ai, 56, 2, R_END);
    }
    for (int i = 0; i < MAX_OPTS && row < R_END; i++) {
        const OptPos *o = &G.opt[i];
        if (!o->active || o->asset != ai) continue;
        char kk[16], d[20]; fmt_price(kk, o->strike); fmt_date(d, o->expiry, -1);
        float bid = opt_bid(ai, o->call, o->strike, o->expiry);
        gfx_textf(1, row, o->call ? C_UP : C_DN, -1, "%s %s %s", kk, o->call ? "CALL" : "PUT", d);
        gfx_textf(32, row, C_FG, -1, "%4.0f %6.2f %6.2f", o->qty, o->cost, bid);
        row++;
    }
    if (row == 19) gfx_text(1, 19, "None. Sell options from the portfolio (3, X).", C_DIM, -1);
}

int key_options(int k) {
    const Asset *a = &G.a[U.cur];
    if (!U.op_entry && (k == K_ESC || k == 'o' || k == 'O')) { U.screen = SCR_ASSET; return 1; }
    if (!is_stock(a) || a->delisted) return 0;
    if (k == K_UP) { if (U.op_row > 0) U.op_row--; return 1; }
    if (k == K_DOWN) { if (U.op_row < OPT_ROWS - 1) U.op_row++; return 1; }
    if (k == K_LEFT) { U.op_put = 0; return 1; }
    if (k == K_RIGHT) { U.op_put = 1; return 1; }
    if (k == '[') { if (U.op_exp > 0) U.op_exp--; return 1; }
    if (k == ']') { if (U.op_exp < 2) U.op_exp++; return 1; }
    /* digits are the hub keys until Enter starts a quantity */
    if (!U.op_entry) {
        if (k == K_ENTER) { U.op_entry = 1; U.op_typed = 0; return 1; }
        return 0;
    }
    if (k == K_ESC) { U.op_entry = 0; return 1; }
    if (k >= '0' && k <= '9') {
        int q = U.op_qty * 10 + (k - '0');
        if (U.op_qty == 1 && !U.op_typed) q = k - '0';
        U.op_typed = 1;
        U.op_qty = q > 9999 ? 9999 : q;
        return 1;
    }
    if (k == K_BS) { U.op_qty /= 10; U.op_typed = 1; return 1; }
    if (k == '+' || k == '=' || k == '-') {   /* 1, 2, 5, 10, 20 ... contracts */
        int q = (int)ladder(U.op_qty, k == '-' ? -1 : 1);
        U.op_qty = q < 1 ? 1 : q > 9999 ? 9999 : q; U.op_typed = 1;
        return 1;
    }
    if (k == K_ENTER) {
        char err[64];
        if (U.op_qty < 1) U.op_qty = 1;
        float strike = opt_strike(U.cur, U.op_row - OPT_ROWS / 2);
        if (opt_buy(U.cur, !U.op_put, strike, opt_expiry(U.op_exp), (float)U.op_qty, err, sizeof err)) {
            ui_msg(C_UP, "%s", EV.msg); EV.msg[0] = 0;
        } else { ui_msg(C_DN, "%s", err); game_sfx(SFX_ERROR); }
        U.op_typed = 0; U.op_entry = 0;
        return 1;
    }
    U.op_entry = 0;   /* any other key ends the entry */
    return 0;
}

#ifdef PM_NATIVE
/* the settings list for an app that draws its own: 0 heading, 1 value, -1 past
 * the end, -2 a row that only makes sense on the handheld's screen */
int setx_row(int i, const char **label, char *val) {
    if (i >= NSI_ALL - 3) return -1;
    const SItem *it = &SITEMS[i];
    const int *skip[] = { &CFG.text_size, &CFG.font, &CFG.mview, &CFG.bold, &CFG.tabs_bottom, &CFG.boxed, &CFG.key_repeat,
        &CFG.hdr_date, &CFG.hdr_speed, &CFG.hdr_cash, &CFG.hdr_equity, &CFG.hdr_daypl, &CFG.hdr_return, &CFG.chart_pal,
        &CFG.quick_slot, &CFG.confirm_overwrite };
    for (unsigned k = 0; k < sizeof skip / sizeof *skip; k++) if (it->v == skip[k]) return -2;
    if (it->kind == V_ACT) return -2;
    *label = it->label; val[0] = 0;
    if (it->kind == V_HEAD) return !strncmp(it->label, "HEADER", 6) || !strncmp(it->label, "FILES", 5) ? -2 : 0;
    item_val(it, val);
    if (it->v == &CFG.volume) sprintf(val, "%d", CFG.volume);
    else if (it->kind == V_NUM && it->v != &CFG.custom_cash) sprintf(val, "%d", *it->v);
    return it->kind == V_ONOFF ? 2 + (*it->v != 0) : 1;
}
void setx_step(int i, int d) { if (i >= 0 && i < NSI_ALL - 3 && SITEMS[i].v) change_item(&SITEMS[i], d); }
#endif
