/* Settings: defaults, the settings.config file, and applying a theme. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "settings.h"
#include "game.h"
#include "gfx.h"
#include "platform.h"

#define CONFIG_FILE "settings.config"

Settings CFG;
const int AUTOSAVE_DAYS[NUM_AUTOSAVE] = { 0, 5, 10, 20, 50 };
const char *CUR = "$";

/* ---------- themes: 16 colours in the order of the C_* names ---------- */
/*                        BG        FG        DIM       DARK      UP        DN        UPBG      DNBG
                          HI        CYAN      BAR       MAG       ORANGE    SEL       LIGHT     PANEL */
static const uint32_t THEMES[NUM_THEMES][16] = {
    { 0x0B0F14, 0xE8ECEF, 0x8A949E, 0x39424B, 0, 0, 0, 0,
      0xFFD166, 0x5BC8F5, 0x1C3A5E, 0xD07CFF, 0xFF9F43, 0x24486E, 0xC0C8D0, 0x161D26 },
    { 0x0A0600, 0xFFB347, 0xA8742A, 0x3A2800, 0, 0, 0, 0,
      0xFFE0A0, 0xFFC94D, 0x2E1E00, 0xFF8A3D, 0xFF6A00, 0x4A3200, 0xFFD58A, 0x170E00 },
    { 0x020A04, 0x7CFF7C, 0x3FA34F, 0x123A1A, 0, 0, 0, 0,
      0xD8FFD0, 0x5CFFC0, 0x0B2E14, 0xB0FF60, 0xE8FF50, 0x1A4A26, 0xB0FFB0, 0x07160B },
    { 0xF2F4F7, 0x14181C, 0x5E6872, 0xC6CDD4, 0, 0, 0, 0,
      0x8A4B00, 0x0A6FA8, 0xC9D6E6, 0x8A2BB8, 0xB85000, 0xBFD4F0, 0x2A3440, 0xE2E7EE },
    { 0x000000, 0xFFFFFF, 0xC8C8C8, 0x606060, 0, 0, 0, 0,
      0xFFFF00, 0x00FFFF, 0x0000A8, 0xFF40FF, 0xFF8000, 0x0050C0, 0xFFFFFF, 0x1C1C1C },
};
static const char *THEME_NAMES[NUM_THEMES] = { "Dark", "Amber", "Green CRT", "Light", "High contrast" };
static const char *THEME_KEYS[NUM_THEMES] = { "dark", "amber", "green", "light", "contrast" };

/* up, down, up background, down background; on dark and on light themes */
static const uint32_t UPDOWN_DARK[NUM_UPDOWN][4] = {
    { 0x3DDC84, 0xFF5C5C, 0x123A24, 0x4A1A1A },
    { 0xFF5C5C, 0x3DDC84, 0x4A1A1A, 0x123A24 },
    { 0x4DA6FF, 0xFF9F1C, 0x102A4A, 0x4A2A08 },
};
static const uint32_t UPDOWN_LIGHT[NUM_UPDOWN][4] = {
    { 0x0A8A3E, 0xD02B2B, 0xC8EED6, 0xF6D0D0 },
    { 0xD02B2B, 0x0A8A3E, 0xF6D0D0, 0xC8EED6 },
    { 0x1F6FD0, 0xC25E00, 0xCFE2F8, 0xF8DEC4 },
};
static const char *UPDOWN_NAMES[NUM_UPDOWN] = { "Green up / red down", "Red up / green down", "Blue up / orange down" };
static const char *UPDOWN_KEYS[NUM_UPDOWN] = { "green-red", "red-green", "blue-orange" };

/* ---------- currencies (symbol only; amounts are not converted) ---------- */
static const char *CUR_SYM[NUM_CURRENCIES]  = { "$", "\x80", "\x81", "\x82", "\x83", "\x84", "\x85", "P$" };
static const char *CUR_NAME[NUM_CURRENCIES] = { "Dollar $", "Euro \x80", "Pound \x81", "Yen \x82",
                                                "Rupee \x83", "Bitcoin \x84", "Won \x85", "PicoDollar P$" };
static const char *CUR_KEY[NUM_CURRENCIES]  = { "usd", "eur", "gbp", "jpy", "inr", "btc", "krw", "pico" };

const char *theme_name(int t) { return THEME_NAMES[t]; }
const char *updown_name(int u) { return UPDOWN_NAMES[u]; }
const char *currency_name(int c) { return CUR_NAME[c]; }
const char *currency_symbol(int c) { return CUR_SYM[c]; }

void settings_defaults(void) {
    memset(&CFG, 0, sizeof CFG);
    CFG.autosave = 3;            /* 20 days */
    CFG.save_on_menu = 1;
    CFG.confirm_overwrite = 1;
    CFG.quick_slot = 1;
    CFG.sound = 1;
    CFG.volume = 5;
    CFG.speed = 1;
    CFG.autopause = 1;
    CFG.stocks = 24; CFG.coins = 10; CFG.brokers = 24;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void settings_apply(void) {
    CFG.autosave = clampi(CFG.autosave, 0, NUM_AUTOSAVE - 1);
    CFG.quick_slot = clampi(CFG.quick_slot, 1, NUM_SAVE_SLOTS - 1);
    CFG.currency = clampi(CFG.currency, 0, NUM_CURRENCIES - 1);
    CFG.theme = clampi(CFG.theme, 0, NUM_THEMES - 1);
    CFG.updown = clampi(CFG.updown, 0, NUM_UPDOWN - 1);
    CFG.volume = clampi(CFG.volume, 1, 10);
    CFG.speed = clampi(CFG.speed, 0, 5);
    CFG.stocks = clampi(CFG.stocks, 6, MAX_STOCKS);
    CFG.coins = clampi(CFG.coins, 0, MAX_COINS);
    CFG.brokers = clampi(CFG.brokers, 0, MAX_BROKERS);
    memcpy(PALETTE, THEMES[CFG.theme], sizeof PALETTE);
    const uint32_t *ud = (CFG.theme == TH_LIGHT ? UPDOWN_LIGHT : UPDOWN_DARK)[CFG.updown];
    PALETTE[C_UP] = ud[0]; PALETTE[C_DN] = ud[1]; PALETTE[C_UPBG] = ud[2]; PALETTE[C_DNBG] = ud[3];
    CUR = CUR_SYM[CFG.currency];
    gfx_bold = CFG.bold;
    plat_palette_changed();
    gfx_invalidate();
}

/* ---------- the .config file ---------- */
static const char *onoff(int v) { return v ? "on" : "off"; }

int settings_save(void) {
    if (!plat_fs_ready()) return 0;
    void *f = plat_fopen(CONFIG_FILE, 1);
    if (!f) return 0;
    static char b[1024];
    char as[8];
    if (CFG.autosave) snprintf(as, sizeof as, "%d", AUTOSAVE_DAYS[CFG.autosave]); else strcpy(as, "off");
    int n = snprintf(b, sizeof b,
        "# PicoMarket settings. Edit here or in the game (main menu > Settings).\n"
        "# autosave: off, 5, 10, 20 or 50 (trading days)\n"
        "autosave=%s\n"
        "save_on_menu=%s\n"
        "confirm_overwrite=%s\n"
        "# quick_slot: save slot F5 writes to, 1-8\n"
        "quick_slot=%d\n"
        "# currency: usd eur gbp jpy inr btc krw pico (symbol only)\n"
        "currency=%s\n"
        "# theme: dark amber green light contrast\n"
        "theme=%s\n"
        "# updown: green-red red-green blue-orange\n"
        "updown=%s\n"
        "bold_text=%s\n"
        "# tab_bar: top or bottom\n"
        "tab_bar=%s\n"
        "# panels: plain or boxed\n"
        "panels=%s\n"
        "sound=%s\n"
        "# volume: 1-10\n"
        "volume=%d\n"
        "# start_speed: 1-6 (x1 x2 x4 x8 x20 MAX)\n"
        "start_speed=%d\n"
        "auto_pause=%s\n"
        "# world size for new games: stocks 6-64, coins 0-32, ai_brokers 0-48\n"
        "stocks=%d\n"
        "coins=%d\n"
        "ai_brokers=%d\n",
        as,
        onoff(CFG.save_on_menu), onoff(CFG.confirm_overwrite), CFG.quick_slot,
        CUR_KEY[CFG.currency], THEME_KEYS[CFG.theme], UPDOWN_KEYS[CFG.updown], onoff(CFG.bold),
        CFG.tabs_bottom ? "bottom" : "top", CFG.boxed ? "boxed" : "plain", onoff(CFG.sound),
        CFG.volume, CFG.speed + 1, onoff(CFG.autopause), CFG.stocks, CFG.coins, CFG.brokers);
    if (n >= (int)sizeof b) n = (int)sizeof b - 1;   /* cannot happen: b is large enough */
    int ok = plat_fwrite(f, b, n) == n;
    return plat_fclose(f) && ok;
}

static int pick(const char *v, const char *const *keys, int n, int dflt) {
    for (int i = 0; i < n; i++) if (!strcmp(v, keys[i])) return i;
    return dflt;
}
static int yes(const char *v) { return !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "1") || !strcmp(v, "true"); }

int settings_load(void) {
    settings_defaults();
    if (!plat_fs_ready()) return 0;
    void *f = plat_fopen(CONFIG_FILE, 0);
    if (!f) return 0;
    static char buf[2048];
    int n = plat_fread(f, buf, sizeof buf - 1);
    plat_fclose(f);
    if (n < 0) n = 0;
    buf[n] = 0;
    for (char *l = strtok(buf, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        while (*l == ' ' || *l == '\t') l++;
        if (*l == '#' || !*l) continue;
        char *eq = strchr(l, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = l, *v = eq + 1;
        for (char *e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--) *e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (char *e = v + strlen(v) - 1; e >= v && (*e == ' ' || *e == '\t'); e--) *e = 0;
        for (char *c = v; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        if (!strcmp(k, "autosave")) {
            int d = atoi(v); CFG.autosave = 0;
            for (int i = 1; i < NUM_AUTOSAVE; i++) if (AUTOSAVE_DAYS[i] == d) CFG.autosave = i;
        }
        else if (!strcmp(k, "save_on_menu")) CFG.save_on_menu = yes(v);
        else if (!strcmp(k, "confirm_overwrite")) CFG.confirm_overwrite = yes(v);
        else if (!strcmp(k, "quick_slot")) CFG.quick_slot = atoi(v);
        else if (!strcmp(k, "currency")) CFG.currency = pick(v, CUR_KEY, NUM_CURRENCIES, 0);
        else if (!strcmp(k, "theme")) CFG.theme = pick(v, THEME_KEYS, NUM_THEMES, 0);
        else if (!strcmp(k, "updown")) CFG.updown = pick(v, UPDOWN_KEYS, NUM_UPDOWN, 0);
        else if (!strcmp(k, "bold_text")) CFG.bold = yes(v);
        else if (!strcmp(k, "tab_bar")) CFG.tabs_bottom = !strcmp(v, "bottom");
        else if (!strcmp(k, "panels")) CFG.boxed = !strcmp(v, "boxed");
        else if (!strcmp(k, "sound")) CFG.sound = yes(v);
        else if (!strcmp(k, "volume")) CFG.volume = atoi(v);
        else if (!strcmp(k, "start_speed")) CFG.speed = atoi(v) - 1;
        else if (!strcmp(k, "auto_pause")) CFG.autopause = yes(v);
        else if (!strcmp(k, "stocks")) CFG.stocks = atoi(v);
        else if (!strcmp(k, "coins")) CFG.coins = atoi(v);
        else if (!strcmp(k, "ai_brokers")) CFG.brokers = atoi(v);
    }
    return 1;
}
