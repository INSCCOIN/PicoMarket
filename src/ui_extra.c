/* Settings menu (main menu only), full-screen price chart, options chain. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "ui.h"

static const char *SPEEDS[] = { "x1", "x2", "x4", "x8", "x20", "MAX" };

/* ================= settings ================= */
enum { S_AUTOSAVE, S_SAVEMENU, S_CONFIRM, S_QUICK, S_CURRENCY, S_THEME, S_UPDOWN, S_BOLD,
       S_TABS, S_PANELS, S_SOUND, S_VOLUME, S_SPEED, S_PAUSE, S_STOCKS, S_COINS, S_BROKERS,
       S_SDCARD, S_DEFAULTS, S_BACK, NUM_S };

static const struct { int item; const char *head; } SLINES[] = {
    { -1, "SAVING" }, { S_AUTOSAVE, 0 }, { S_SAVEMENU, 0 }, { S_CONFIRM, 0 }, { S_QUICK, 0 },
    { -1, "MONEY" }, { S_CURRENCY, 0 },
    { -1, "LOOK" }, { S_THEME, 0 }, { S_UPDOWN, 0 }, { S_BOLD, 0 }, { S_TABS, 0 }, { S_PANELS, 0 },
    { -1, "SOUND" }, { S_SOUND, 0 }, { S_VOLUME, 0 },
    { -1, "GAME" }, { S_SPEED, 0 }, { S_PAUSE, 0 },
    { -1, "NEW WORLDS" }, { S_STOCKS, 0 }, { S_COINS, 0 }, { S_BROKERS, 0 },
    { -1, "SD CARD" }, { S_SDCARD, 0 }, { S_DEFAULTS, 0 }, { S_BACK, 0 },
};
#define NSLINES (int)(sizeof SLINES / sizeof SLINES[0])
#define SET_ROWS 20

static const char *ON(int v) { return v ? "On" : "Off"; }

static void item_text(int it, const char **label, char *val) {
    val[0] = 0;
    switch (it) {
        case S_AUTOSAVE: *label = "Autosave every";
            if (CFG.autosave) sprintf(val, "%d days", AUTOSAVE_DAYS[CFG.autosave]); else strcpy(val, "Off"); break;
        case S_SAVEMENU: *label = "Autosave on exit to menu"; strcpy(val, ON(CFG.save_on_menu)); break;
        case S_CONFIRM:  *label = "Ask before overwriting"; strcpy(val, ON(CFG.confirm_overwrite)); break;
        case S_QUICK:    *label = "Quick-save (F5) slot"; sprintf(val, "%d", CFG.quick_slot); break;
        case S_CURRENCY: *label = "Currency"; strcpy(val, currency_name(CFG.currency)); break;
        case S_THEME:    *label = "Colour theme"; strcpy(val, theme_name(CFG.theme)); break;
        case S_UPDOWN:   *label = "Up/down colours"; strcpy(val, updown_name(CFG.updown)); break;
        case S_BOLD:     *label = "Bold text"; strcpy(val, ON(CFG.bold)); break;
        case S_TABS:     *label = "Tab bar"; strcpy(val, CFG.tabs_bottom ? "Bottom" : "Top"); break;
        case S_PANELS:   *label = "Panels"; strcpy(val, CFG.boxed ? "Boxed" : "Plain"); break;
        case S_SOUND:    *label = "Trade sounds"; strcpy(val, ON(CFG.sound)); break;
        case S_VOLUME:   *label = "Volume";
            for (int i = 0; i < 10; i++) val[i] = i < CFG.volume ? '#' : '.';
            val[10] = 0; break;
        case S_SPEED:    *label = "Clock speed at start"; strcpy(val, SPEEDS[CFG.speed]); break;
        case S_PAUSE:    *label = "Pause on alerts & stops"; strcpy(val, ON(CFG.autopause)); break;
        case S_STOCKS:   *label = "Stocks"; sprintf(val, "%d (max %d)", CFG.stocks, MAX_STOCKS); break;
        case S_COINS:    *label = "Crypto coins"; sprintf(val, "%d (max %d)", CFG.coins, MAX_COINS); break;
        case S_BROKERS:  *label = "AI brokers"; sprintf(val, "%d (max %d)", CFG.brokers, MAX_BROKERS); break;
        case S_SDCARD:   *label = "SD card & save files..."; strcpy(val, plat_fs_ready() ? "Ready" : "No card"); break;
        case S_DEFAULTS: *label = U.set_confirm ? "Press Enter again to reset" : "Restore defaults"; break;
        case S_BACK:     *label = "Save settings & back"; break;
    }
}

static int line_of_item(int it) {
    for (int i = 0; i < NSLINES; i++) if (SLINES[i].item == it) return i;
    return 0;
}

static void scr_sdcard(void) {
    gfx_rows(0, 1, C_BAR);
    gfx_text(0, 0, "SD CARD", C_HI, C_BAR);
    char info[64];
    int ok = plat_fs_info(info, sizeof info);
    gfx_text(0, 2, info, ok ? C_UP : C_DN, -1);
    gfx_text(0, 3, "Files live in the PicoMarket folder on the card.", C_DIM, -1);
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
        gfx_text(0, 18, "Insert a FAT32 card, then press R.", C_ORANGE, -1);
        gfx_text(0, 19, "Saving needs a card; the game still plays.", C_DIM, -1);
    }
    gfx_text(0, 21, "Saves are plain text: you can read them on a PC.", C_DIM, -1);
    gfx_text(0, 22, "Edited saves still load, with a warning.", C_DIM, -1);
    gfx_text(0, 25, "Up/Dn  D:delete  R:rescan card  Esc:back", C_DIM, -1);
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, 24, U.msg, U.msg_col, -1);
}

static int key_sdcard(int k) {
    if (k == K_UP) { if (U.set_sd_sel > 0) U.set_sd_sel--; U.confirm_slot = -1; return 1; }
    if (k == K_DOWN) { if (U.set_sd_sel < NUM_SAVE_SLOTS - 1) U.set_sd_sel++; U.confirm_slot = -1; return 1; }
    if (k == K_ESC || k == K_BS) { U.set_sd = 0; U.confirm_slot = -1; return 1; }
    if (k == 'r' || k == 'R') {
        plat_fs_rescan();
        ui_msg(plat_fs_ready() ? C_UP : C_DN, plat_fs_ready() ? "Card found" : "No card found");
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

void scr_settings(void) {
    if (U.set_sd) { scr_sdcard(); return; }
    gfx_rows(0, 1, C_BAR);
    gfx_text(0, 0, "SETTINGS", C_HI, C_BAR);
    gfx_text(20, 0, plat_fs_ready() ? "saved to SD card" : "no SD card", C_LIGHT, C_BAR);
    int cur = line_of_item(U.set_sel);
    if (cur < U.set_scroll + 1) U.set_scroll = cur - 1 < 0 ? 0 : cur - 1;
    if (cur >= U.set_scroll + SET_ROWS) U.set_scroll = cur - SET_ROWS + 1;
    for (int r = 0; r < SET_ROWS && U.set_scroll + r < NSLINES; r++) {
        int li = U.set_scroll + r, row = 2 + r;
        if (SLINES[li].item < 0) { gfx_text(0, row, SLINES[li].head, C_CYAN, -1); continue; }
        int it = SLINES[li].item, sel = it == U.set_sel, bg = sel ? C_SEL : -1;
        if (sel) hl_row(row, C_SEL);
        const char *label = ""; char val[32];
        item_text(it, &label, val);
        gfx_text(2, row, label, it == S_BACK ? C_UP : C_FG, bg);
        if (val[0]) gfx_textf(28, row, sel ? C_HI : C_LIGHT, bg, sel && it < S_SDCARD ? "< %s >" : "  %s", val);
    }
    /* a small sample so colour changes are visible at once */
    gfx_rows(23, 1, C_PANEL);
    char m[24]; fmt_money(m, 12345.67);
    gfx_textf(0, 23, C_FG, C_PANEL, " Sample: %s", m);
    gfx_text(22, 23, "+2.41%", C_UP, C_PANEL);
    gfx_text(30, 23, "-1.07%", C_DN, C_PANEL);
    gfx_text(38, 23, "NOVA", C_HI, C_PANEL);
    gfx_text(44, 23, "BTC", C_CYAN, C_PANEL);
    if (U.msg[0] && plat_ms() < U.msg_until) gfx_text(0, 24, U.msg, U.msg_col, -1);
    gfx_text(0, 25, "Up/Dn pick  Left/Right change  Enter  Esc:save", C_DIM, -1);
}

static void leave_settings(void) {
    if (settings_save()) ui_msg(C_UP, "Settings saved to the SD card");
    else ui_msg(C_ORANGE, "No SD card: settings last until power-off");
    U.screen = SCR_MENU;
}

int key_settings(int k) {
    if (U.set_sd) return key_sdcard(k);
    if (k == K_UP) { U.set_sel = (U.set_sel + NUM_S - 1) % NUM_S; U.set_confirm = 0; return 1; }
    if (k == K_DOWN) { U.set_sel = (U.set_sel + 1) % NUM_S; U.set_confirm = 0; return 1; }
    if (k == K_ESC) { leave_settings(); return 1; }
    int d = k == K_RIGHT ? 1 : k == K_LEFT ? -1 : 0;
    if (k == K_ENTER && U.set_sel < S_SDCARD) d = 1;
    if (d) {
#define CYCLE(v, n) (v) = ((v) + d + (n)) % (n)
        switch (U.set_sel) {
            case S_AUTOSAVE: CYCLE(CFG.autosave, NUM_AUTOSAVE); break;
            case S_SAVEMENU: CFG.save_on_menu ^= 1; break;
            case S_CONFIRM:  CFG.confirm_overwrite ^= 1; break;
            case S_QUICK:    CFG.quick_slot = (CFG.quick_slot - 1 + d + 8) % 8 + 1; break;
            case S_CURRENCY: CYCLE(CFG.currency, NUM_CURRENCIES); break;
            case S_THEME:    CYCLE(CFG.theme, NUM_THEMES); break;
            case S_UPDOWN:   CYCLE(CFG.updown, NUM_UPDOWN); break;
            case S_BOLD:     CFG.bold ^= 1; break;
            case S_TABS:     CFG.tabs_bottom ^= 1; break;
            case S_PANELS:   CFG.boxed ^= 1; break;
            case S_SOUND:    CFG.sound ^= 1; if (CFG.sound) game_sfx(SFX_BUY); break;
            case S_VOLUME:
                CFG.volume += d;
                if (CFG.volume < 1) CFG.volume = 1;
                if (CFG.volume > 10) CFG.volume = 10;
                if (CFG.sound) plat_tone(1000, 80, CFG.volume);
                break;
            case S_SPEED:    CYCLE(CFG.speed, 6); break;
            case S_PAUSE:    CFG.autopause ^= 1; break;
            case S_STOCKS:   CFG.stocks += d * 2; break;
            case S_COINS:    CFG.coins += d; break;
            case S_BROKERS:  CFG.brokers += d * 2; break;
            default: break;
        }
#undef CYCLE
        if (U.set_sel < S_SDCARD) { settings_apply(); return 1; }
    }
    if (k == K_ENTER) {
        if (U.set_sel == S_SDCARD) { U.set_sd = 1; U.set_sd_sel = 0; U.confirm_slot = -1; }
        else if (U.set_sel == S_DEFAULTS) {
            if (!U.set_confirm) { U.set_confirm = 1; return 1; }
            settings_defaults(); settings_apply(); U.set_confirm = 0;
            ui_msg(C_UP, "Defaults restored");
        } else if (U.set_sel == S_BACK) leave_settings();
        return 1;
    }
    return 0;
}

/* ================= full-screen chart ================= */
static const int CH_RANGES[] = { 30, 60, 120, 200 };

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

void scr_chart(void) {
    int ai = U.cur;
    const Asset *a = &G.a[ai];
    char b1[24], b2[24];
    int avail = bars_available(ai);
    int n = CH_RANGES[U.ch_range];
    if (n > avail) n = avail;
    n += 1;                                    /* plus today's live bar */
    if (U.ch_cursor > n - 1) U.ch_cursor = n - 1;
    if (U.ch_cursor < 0) U.ch_cursor = 0;

    float dc = a->prev_close > 0 ? a->price / a->prev_close - 1 : 0;
    fmt_price(b1, a->price); fmt_pct(b2, dc);
    gfx_text(0, 2, a->tk, a->crypto ? C_CYAN : C_HI, -1);
    gfx_textf(6, 2, C_FG, -1, "%.20s", a->name);
    gfx_text(28, 2, b1, C_FG, -1);
    gfx_text(29 + (int)strlen(b1), 2, b2, pct_color(dc), -1);
    gfx_textf(46, 2, C_DIM, -1, "%3dd", n - 1);

    int x = 0, y = ROWY(3), w = SCR_W, h = 15 * CH - 2;
    int vy = ROWY(18), vh = 3 * CH - 2;
    gfx_fill(x, y, w, h, C_PANEL);
    gfx_fill(x, vy, w, vh, C_PANEL);
    if (CFG.boxed) { gfx_box(x, y, w, h, C_DARK); gfx_box(x, vy, w, vh, C_DARK); }
    if (n < 2) { gfx_text_px(8, y + 8, "New listing: the chart fills in day by day.", C_DIM, -1); }
    else {
        float lo = 1e30f, hi = -1e30f, vmax = 1e-9f;
        for (int k = 0; k < n; k++) {
            float o, hh, ll, c; bar_at(ai, k, n, &o, &hh, &ll, &c);
            if (ll < lo) lo = ll;
            if (hh > hi) hi = hh;
            float v = vol_back(ai, n - 1 - k); if (v > vmax) vmax = v;
        }
        if (hi <= lo) { hi = lo * 1.01f + 1e-6f; lo *= 0.99f; }
        float pad = (hi - lo) * 0.05f; hi += pad; lo -= pad;
#define YP(v) (y + 1 + (int)((hi - (v)) / (hi - lo) * (h - 3)))
        for (int g = 1; g < 5; g++) gfx_fill(x, y + h * g / 5, w, 1, C_DARK);
        int plot_w = w - 4;
        int candles = U.candles && plot_w / n >= 3;
        int lastx = -1, lasty = 0;
        int ma_len[2] = { 20, 50 }, ma_col[2] = { C_HI, C_MAG };
        int mpx[2] = { -1, -1 }, mpy[2] = { 0, 0 };
        for (int k = 0; k < n; k++) {
            float o, hh, ll, c; bar_at(ai, k, n, &o, &hh, &ll, &c);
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
                gfx_fill(x0 + 1, t, bw, b - t + 1, col);
            } else {
                int cy = YP(c);
                if (lastx >= 0) gfx_line(lastx, lasty, cx, cy, C_CYAN);
                lastx = cx; lasty = cy;
            }
            /* volume */
            float v = vol_back(ai, n - 1 - k);
            int vhgt = (int)(v / vmax * (vh - 3));
            if (vhgt > 0) gfx_fill(x0 + (x1 - x0 > 2), vy + vh - 1 - vhgt, x1 - x0 > 2 ? x1 - x0 - 1 : 1, vhgt, col == C_UP ? C_UPBG : C_DNBG);
            if (vhgt > 0 && x1 - x0 <= 2) gfx_pixel(cx, vy + vh - 1 - vhgt, col);
            /* moving averages */
            if (U.ch_ma) for (int m = 0; m < 2; m++) {
                float mv = ma_at(ai, n - 1 - k, ma_len[m]);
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
#undef YP
    }

    /* cursor readout */
    int back = U.ch_cursor;
    if (n >= 2) {
        float o, hh, ll, c; bar_at(ai, n - 1 - back, n, &o, &hh, &ll, &c);
        char d[24];
        if (back == 0) strcpy(d, "Today"); else fmt_date(d, G.day - back, -1);
        float prev = close_back(ai, back + 1);
        float ch = prev > 0 && back + 1 <= avail ? c / prev - 1 : 0;
        char so[16], sh[16], sl[16], sc[16], pc[12], vq[16];
        fmt_price(so, o); fmt_price(sh, hh); fmt_price(sl, ll); fmt_price(sc, c); fmt_pct(pc, ch);
        fmt_qty(vq, a, vol_back(ai, back));
        gfx_textf(0, 21, C_FG, -1, "%-12s O %s H %s L %s", d, so, sh, sl);
        gfx_textf(0, 22, C_FG, -1, "Close %s", sc);
        gfx_text(7 + (int)strlen(sc), 22, pc, pct_color(ch), -1);
        gfx_textf(26, 22, C_DIM, -1, "Vol %s", vq);
        if (U.ch_ma) {
            float m20 = ma_at(ai, back, 20), m50 = ma_at(ai, back, 50);
            char s20[16] = "-", s50[16] = "-";
            if (m20 > 0) fmt_price(s20, m20);
            if (m50 > 0) fmt_price(s50, m50);
            gfx_textf(0, 23, C_HI, -1, "MA20 %s", s20);
            gfx_textf(18, 23, C_MAG, -1, "MA50 %s", s50);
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
    if (k == '[') { if (U.ch_range > 0) U.ch_range--; return 1; }
    if (k == ']') { if (U.ch_range < 3) U.ch_range++; return 1; }
    if (k == 'v' || k == 'V') { U.candles = !U.candles; return 1; }
    if (k == 'm' || k == 'M') { U.ch_ma = !U.ch_ma; return 1; }
    if (k == K_UP) { do U.cur = (U.cur + G.nassets - 1) % G.nassets; while (G.a[U.cur].delisted); return 1; }
    if (k == K_DOWN) { do U.cur = (U.cur + 1) % G.nassets; while (G.a[U.cur].delisted); return 1; }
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
    if (a->crypto || a->delisted) { gfx_text(0, 4, "Options trade on listed stocks only.", C_DIM, -1); return; }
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
    double cost = (double)ask * U.op_qty * OPT_MULT + (G.freetrade ? 0 : 0.65 * U.op_qty);
    fmt_price(b1, k); fmt_money(b2, cost); fmt_price(b3, call ? k + ask : k - ask);
    gfx_rows(13, 1, C_PANEL);
    gfx_textf(0, 13, call ? C_UP : C_DN, C_PANEL, " %s %s %s", a->tk, b1, call ? "CALL" : "PUT");
    gfx_textf(18, 13, C_FG, C_PANEL, "x%d = %s", U.op_qty, b2);
    gfx_textf(0, 14, C_DIM, -1, "Break-even %s  Delta %+.2f  Theo %.2f", b3, dl, th);
    char fc[24]; fmt_money(fc, free_cash(0));
    gfx_textf(0, 15, C_DIM, -1, "Contracts: type a number. Free cash %s", fc);
    gfx_text(0, 16, call ? "Pays if the price ends above the strike." : "Pays if the price ends below the strike.", C_DIM, -1);

    /* holdings on this stock */
    gfx_rows(18, 1, C_PANEL);
    gfx_text(0, 18, " YOUR OPTIONS ON THIS STOCK       qty   paid    bid", C_DIM, C_PANEL);
    int row = 19;
    for (int i = 0; i < MAX_OPTS && row < 24; i++) {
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
    if (k == K_ESC || k == 'o' || k == 'O') { U.screen = SCR_ASSET; return 1; }
    if (a->crypto || a->delisted) return 0;
    if (k == K_UP) { if (U.op_row > 0) U.op_row--; return 1; }
    if (k == K_DOWN) { if (U.op_row < OPT_ROWS - 1) U.op_row++; return 1; }
    if (k == K_LEFT) { U.op_put = 0; return 1; }
    if (k == K_RIGHT) { U.op_put = 1; return 1; }
    if (k == '[') { if (U.op_exp > 0) U.op_exp--; return 1; }
    if (k == ']') { if (U.op_exp < 2) U.op_exp++; return 1; }
    if (k >= '0' && k <= '9') {
        int q = U.op_qty * 10 + (k - '0');
        if (U.op_qty == 1 && !U.op_typed) q = k - '0';
        U.op_typed = 1;
        U.op_qty = q > 9999 ? 9999 : q;
        return 1;
    }
    if (k == K_BS) { U.op_qty /= 10; U.op_typed = 1; return 1; }
    if (k == K_ENTER) {
        char err[64];
        if (U.op_qty < 1) U.op_qty = 1;
        float strike = opt_strike(U.cur, U.op_row - OPT_ROWS / 2);
        if (opt_buy(U.cur, !U.op_put, strike, opt_expiry(U.op_exp), (float)U.op_qty, err, sizeof err)) {
            ui_msg(C_UP, "%s", EV.msg); EV.msg[0] = 0;
        } else { ui_msg(C_DN, "%s", err); game_sfx(SFX_ERROR); }
        U.op_typed = 0;
        return 1;
    }
    return 0;
}
