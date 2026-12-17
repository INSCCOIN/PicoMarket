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

/* ---------- themes: 16 colours in the order of the C_* names ----------
 * Each theme brings its own up/down pair (and their tile backgrounds), tuned to
 * sit well on its background; "Red up / green down" swaps them, and the
 * colour-blind pair (blue/orange) is shared. */
/*                        BG        FG        DIM       DARK      UP        DN        UPBG      DNBG
                          HI        CYAN      BAR       MAG       ORANGE    SEL       LIGHT     PANEL */
static const uint32_t THEMES[NUM_THEMES][16] = {
    /* midnight: deep navy, gold accent */
    { 0x0A0E14, 0xE6EAF0, 0x8892A0, 0x2E3744, 0x34D399, 0xF87171, 0x0F3B2C, 0x47181C,
      0xFBBF24, 0x38BDF8, 0x111C30, 0xC084FC, 0xFB923C, 0x1E3A5F, 0xB8C2CF, 0x131A24 },
    /* amber terminal */
    { 0x0C0700, 0xFFB000, 0xA86F00, 0x3D2800, 0xB5E35D, 0xFF4D2E, 0x2A3300, 0x441400,
      0xFFE6A8, 0xFFC857, 0x261800, 0xFF9B54, 0xFF7A00, 0x4A3000, 0xFFD37F, 0x170E00 },
    /* phosphor: green CRT */
    { 0x020B05, 0x6CFF8E, 0x2F9E52, 0x0F3A1C, 0xB6FF6C, 0xFF6A4D, 0x163D10, 0x3F160E,
      0xE2FFD9, 0x5CFFD2, 0x06260F, 0xA8FF60, 0xE8FF50, 0x124A24, 0xA9FFBE, 0x061409 },
    /* daylight */
    { 0xF5F7FA, 0x111827, 0x5B6472, 0xC9D0DA, 0x0F8A4B, 0xD32F2F, 0xCDEFD9, 0xF8D3D3,
      0x9A5B00, 0x0B6EA8, 0xD9E4F2, 0x8B2FC0, 0xC2410C, 0xC7DBF5, 0x334155, 0xE6EBF2 },
    /* high contrast */
    { 0x000000, 0xFFFFFF, 0xC8C8C8, 0x5A5A5A, 0x00FF66, 0xFF3333, 0x004D1F, 0x5C0000,
      0xFFFF00, 0x00FFFF, 0x0000B0, 0xFF40FF, 0xFF9000, 0x0050D0, 0xFFFFFF, 0x1A1A1A },
    /* ocean */
    { 0x041621, 0xDDF3F7, 0x7FA6B2, 0x1C3D4B, 0x3EE6B0, 0xFF7A7A, 0x0B3F3A, 0x452025,
      0x7FF0E6, 0x4FC3F7, 0x0B2C42, 0xA5B4FF, 0xFFB26B, 0x135070, 0xB5DCE6, 0x0A202E },
    /* synthwave */
    { 0x12041E, 0xF7E8FF, 0xA98BC4, 0x3D1F5A, 0x2DF5C4, 0xFF3D7F, 0x0E3D45, 0x4D0F33,
      0xFF71CE, 0x01CDFE, 0x2A0A45, 0xB967FF, 0xFFB86B, 0x52207F, 0xE3C8FF, 0x1D0930 },
    /* paper (light) */
    { 0xF3EAD3, 0x2B2118, 0x7A6A55, 0xD6C7A3, 0x2E7D32, 0xB3261E, 0xD5E3C0, 0xEBC7B8,
      0x8A3B12, 0x1D5D7A, 0xE2D2AC, 0x7B2D6B, 0xB35A00, 0xE5CF96, 0x3D3022, 0xEADFC2 },
    /* graphite (mono) */
    { 0x111111, 0xE6E6E6, 0x8F8F8F, 0x3A3A3A, 0x8FD19E, 0xE38B8B, 0x23352A, 0x3D2626,
      0xFFFFFF, 0xBDBDBD, 0x262626, 0xA6A6A6, 0xD4D4D4, 0x474747, 0xC8C8C8, 0x1B1B1B },
    /* solarized */
    { 0x002B36, 0xEEE8D5, 0x839496, 0x2A4A54, 0x9DB800, 0xE8453F, 0x173D2A, 0x46222A,
      0xB58900, 0x2AA198, 0x073642, 0xD33682, 0xCB4B16, 0x0E4E5E, 0xC8C2AE, 0x04323E },
    /* retro blue */
    { 0x0000AA, 0xFFFFFF, 0xAAAAFF, 0x3434C8, 0x55FF55, 0xFF5555, 0x006040, 0x701040,
      0xFFFF55, 0x55FFFF, 0x000070, 0xFF55FF, 0xFFAA00, 0x0050D0, 0xE0E0FF, 0x00008A },
    /* forest */
    { 0x0C1A11, 0xE5F0E0, 0x8DA891, 0x274230, 0x7BD88F, 0xF07A6A, 0x1A4027, 0x45211C,
      0xE9C46A, 0x8FD6B4, 0x143021, 0xC4A1E0, 0xF4A261, 0x2A5A38, 0xC6DCC6, 0x12241A },
};
static const char *THEME_NAMES[NUM_THEMES] = { "Midnight", "Amber terminal", "Phosphor", "Daylight", "High contrast",
    "Ocean", "Synthwave", "Paper", "Graphite", "Solarized", "Retro blue", "Forest" };
static const char *THEME_KEYS[NUM_THEMES] = { "dark", "amber", "green", "light", "contrast",
    "ocean", "synthwave", "paper", "mono", "solar", "terminal", "forest" };
static int theme_light(int t) { return t == TH_LIGHT || t == TH_PAPER; }

/* accent = the highlight colour (titles, tickers, selected tab) */
static const uint32_t ACCENT_DARK[NUM_ACCENTS]  = { 0, 0xFFD166, 0x5BC8F5, 0xD07CFF, 0xFF9F43, 0x3DDC84, 0xFF6F91, 0xFFFFFF, 0xFF5C5C };
static const uint32_t ACCENT_LIGHT[NUM_ACCENTS] = { 0, 0x8A6A00, 0x0A6FA8, 0x8A2BB8, 0xB85000, 0x0A7A36, 0xB0244F, 0x000000, 0xB01818 };
static const char *ACCENT_NAMES[NUM_ACCENTS] = { "From theme", "Gold", "Sky", "Violet", "Orange", "Green", "Pink", "White/black", "Red" };
static const char *ACCENT_KEYS[NUM_ACCENTS] = { "theme", "gold", "sky", "violet", "orange", "green", "pink", "mono", "red" };
const char *accent_name(int a) { return ACCENT_NAMES[a]; }

const double START_CASH[NUM_START_CASH] = { 10000, 25000, 50000, 100000, 250000, 1000000, 0 };

const int CPU_MHZ[NUM_CPU] = { 125, 150, 200, 250, 276, 300 };

double start_cash_value(int i) {
    if (i == CASH_CUSTOM) return CFG.custom_cash;
    return START_CASH[i < 0 || i >= NUM_START_CASH ? 3 : i];
}

static long long ladder_next(long long x) {   /* 100 200 500 1000 2000 5000 ... */
    long long p = 1; while (p * 10 <= x) p *= 10;
    long long t = x / p;
    return t < 2 ? 2 * p : t < 5 ? 5 * p : 10 * p;
}

int cash_step(int v, int d) {
    long long x = CUSTOM_CASH_MIN, prev = CUSTOM_CASH_MIN;
    if (d > 0) { while (x <= v) x = ladder_next(x); return (int)(x > CUSTOM_CASH_MAX ? CUSTOM_CASH_MAX : x); }
    while (x < v) { prev = x; x = ladder_next(x); }
    return (int)prev;
}
int KEY_REPEAT_MS = 90;
static const int REPEAT_MS[4] = { 0, 160, 90, 45 };
float vol_mult(void) { return CFG.volatility == VOL_CALM ? 0.6f : CFG.volatility == VOL_CHAOTIC ? 1.7f : 1.0f; }

/* the colour-blind pair: up, down, up background, down background */
static const uint32_t BLUE_ORANGE[2][4] = {
    { 0x4DA6FF, 0xFF9F1C, 0x102A4A, 0x4A2A08 },   /* dark themes */
    { 0x1F6FD0, 0xC25E00, 0xCFE2F8, 0xF8DEC4 },   /* light themes */
};
static void set_updown(int mode) {
    const uint32_t *t = THEMES[CFG.theme];
    uint32_t u[4] = { t[C_UP], t[C_DN], t[C_UPBG], t[C_DNBG] };
    if (mode == 2) memcpy(u, BLUE_ORANGE[theme_light(CFG.theme)], sizeof u);
    if (mode == 1) { uint32_t x = u[0]; u[0] = u[1]; u[1] = x; x = u[2]; u[2] = u[3]; u[3] = x; }
    PALETTE[C_UP] = u[0]; PALETTE[C_DN] = u[1]; PALETTE[C_UPBG] = u[2]; PALETTE[C_DNBG] = u[3];
}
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
    CFG.tour = 1;
    CFG.confirm_overwrite = 1;
    CFG.quick_slot = 1;
    CFG.sound = 1;
    CFG.volume = 5;
    CFG.speed = 4;     /* x2 */
    CFG.autopause = 1;
    CFG.stocks = 24; CFG.coins = 10; CFG.brokers = 24;
    CFG.f_options = CFG.f_crypto = CFG.f_short = CFG.f_advorders = 1;
    CFG.f_ipo = CFG.f_bankrupt = CFG.f_takeover = CFG.f_news = CFG.f_earnings = CFG.f_leaders = CFG.f_splits = CFG.f_bonds = CFG.f_etfs = CFG.f_tips = CFG.f_futures = CFG.fut_roll = 1;
    CFG.f_tax = 0; CFG.tax_rate = 20; CFG.tax_lt_rate = 10; CFG.tax_lt_days = 252; CFG.tax_when = 0; CFG.tax_income = 1;
    CFG.side_left = SP_MARKET; CFG.side_right = SP_YOU;
    CFG.fees = FEE_PCT; CFG.start_cash = 3; CFG.custom_cash = 100000; CFG.drip = 0; CFG.chart_pal = 0; CFG.explain = 1; CFG.cpu_speed = 1; CFG.cpu_dynamic = 0; CFG.font = 0; CFG.text_size = 2; CFG.volatility = VOL_NORMAL;
    CFG.money_dec = 2; CFG.price_dec = 0; CFG.date_fmt = DATE_MONTH;
    CFG.hdr_date = CFG.hdr_speed = CFG.hdr_equity = CFG.hdr_return = 1;
    CFG.s_trade = CFG.s_alert = CFG.s_fill = CFG.s_bankrupt = 1;
    CFG.key_repeat = 2;
    CFG.csv_trades = CFG.csv_options = CFG.csv_events = 1; CFG.csv_networth = 1; CFG.csv_every = CSV_WEEK;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void settings_apply(void) {
    CFG.autosave = clampi(CFG.autosave, 0, NUM_AUTOSAVE - 1);
    CFG.quick_slot = clampi(CFG.quick_slot, 1, NUM_SAVE_SLOTS - 1);
    CFG.currency = clampi(CFG.currency, 0, NUM_CURRENCIES - 1);
    CFG.theme = clampi(CFG.theme, 0, NUM_THEMES - 1);
    CFG.updown = clampi(CFG.updown, 0, NUM_UPDOWN - 1);
    CFG.volume = clampi(CFG.volume, 1, 10);
    CFG.speed = clampi(CFG.speed, 0, 14);   /* NSPEED - 1: x100 */
    CFG.stocks = clampi(CFG.stocks, 0, MAX_STOCKS);
    CFG.coins = clampi(CFG.coins, 0, MAX_COINS);
    CFG.brokers = clampi(CFG.brokers, 0, MAX_BROKERS);
    CFG.accent = clampi(CFG.accent, 0, NUM_ACCENTS - 1);
    CFG.fees = clampi(CFG.fees, 0, NUM_FEES - 1);
    CFG.start_cash = clampi(CFG.start_cash, 0, NUM_START_CASH - 1);
    CFG.drip = clampi(CFG.drip, 0, 3);
    CFG.font = clampi(CFG.font, 0, 3);
    CFG.text_size = clampi(CFG.text_size, 0, 4);
    CFG.mview = clampi(CFG.mview, 0, 3);
    CFG.tax_rate = clampi(CFG.tax_rate, 0, 90); CFG.tax_lt_rate = clampi(CFG.tax_lt_rate, 0, 90);
    CFG.tax_lt_days = clampi(CFG.tax_lt_days, 0, 2520); CFG.tax_when = clampi(CFG.tax_when, 0, 1);
    CFG.cpu_speed = clampi(CFG.cpu_speed, 0, NUM_CPU - 1);
    CFG.chart_pal = clampi(CFG.chart_pal, 0, 2);
    CFG.side_left = clampi(CFG.side_left, 0, NUM_SIDE - 1); CFG.side_right = clampi(CFG.side_right, 0, NUM_SIDE - 1);
    CFG.custom_cash = clampi(CFG.custom_cash, CUSTOM_CASH_MIN, CUSTOM_CASH_MAX);
    CFG.volatility = clampi(CFG.volatility, 0, 2);
    CFG.money_dec = clampi(CFG.money_dec, 0, 2);
    CFG.price_dec = clampi(CFG.price_dec, 0, 6);
    CFG.date_fmt = clampi(CFG.date_fmt, 0, 2);
    CFG.key_repeat = clampi(CFG.key_repeat, 0, 3);
    CFG.csv_every = clampi(CFG.csv_every, 0, 3);
    KEY_REPEAT_MS = REPEAT_MS[CFG.key_repeat];
    memcpy(PALETTE, THEMES[CFG.theme], sizeof PALETTE);
    int light = theme_light(CFG.theme);
    if (CFG.accent) PALETTE[C_HI] = (light ? ACCENT_LIGHT : ACCENT_DARK)[CFG.accent];
    set_updown(CFG.updown);
    CUR = CUR_SYM[CFG.currency];
    gfx_bold = CFG.bold;
    gfx_set_font(CFG.font);
    plat_palette_changed();
    gfx_invalidate();
}

void chart_colours(int on) {
    set_updown(on ? 2 : CFG.updown);
    plat_palette_changed();
    gfx_invalidate();
}

/* ---------- the .config file ---------- */
static const char *const ONOFF[] = { "off", "on" };
static const char *const TABPOS[] = { "top", "bottom" };
static const char *const PANELS[] = { "plain", "boxed" };
static const char *const FEEK[] = { "percent", "none", "flat" };
static const char *const VOLK[] = { "calm", "normal", "chaotic" };
static const char *const DATEK[] = { "month", "day", "hidden" };
static const char *const NUMK[] = { "full", "short" };
static const char *const REPK[] = { "off", "slow", "normal", "fast" };
static const char *const CSVK[] = { "day", "week", "month", "save" };
static const char *const CASHK[] = { "10k", "25k", "50k", "100k", "250k", "1m", "custom" };
static const char *const TAXWK[] = { "sale", "yearly" };
static const char *const MVIEWK[] = { "compact", "prices", "value", "big" };
static const char *const CPUK[] = { "125", "150", "200", "250", "276", "300" };
static const char *const FONTK[] = { "spleen", "tamzen", "gohu", "crisp" };
static const char *const TSIZEK[] = { "smallest", "small", "normal", "large", "largest" };
static const char *const DRIPK[] = { "off", "stocks", "bonds", "all" };
static const char *const CHARTK[] = { "standard", "hollow", "colourblind" };
static const char *const SIDEK[] = { "market", "movers", "you", "holdings", "watchlist", "crypto", "economy", "off" };
int plat_side_panels;
static const char *const PDECK[] = { "auto", "0", "1", "2", "3", "4", "6" };

/* one line per setting: key, comment (printed above it), value */
typedef struct { const char *key, *note; int *v; const char *const *names; int n, lo, add; } Key;
#define E(k, note, f, names) { k, note, &CFG.f, names, (int)(sizeof names / sizeof names[0]), 0, 0 }
#define B(k, note, f) { k, note, &CFG.f, ONOFF, 2, 0, 0 }
#define N(k, note, f, lo, add) { k, note, &CFG.f, NULL, 0, lo, add }
static const Key KEYS[] = {
    N("autosave", "autosave: off, 5, 10, 20 or 50 (trading days)", autosave, 0, 0),
    B("save_on_menu", 0, save_on_menu),
    B("confirm_overwrite", 0, confirm_overwrite),
    N("quick_slot", "quick_slot: save slot F5 writes to, 1-8", quick_slot, 1, 0),
    E("currency", "currency: usd eur gbp jpy inr btc krw pico (symbol only)", currency, CUR_KEY),
    E("theme", "theme: dark amber green light contrast ocean synthwave paper mono solar terminal forest", theme, THEME_KEYS),
    E("accent", "accent: theme gold sky violet orange green pink mono red", accent, ACCENT_KEYS),
    E("updown", "updown: green-red red-green blue-orange", updown, UPDOWN_KEYS),
    E("market_view", "market_view: compact, prices (open high low bid ask), value (cap P/E yield range P&L) or big (large text)", mview, MVIEWK),
    E("font", "font: spleen (default), tamzen (thin, classic terminal), gohu (compact, airy) or crisp (sharp, from Terminus)", font, FONTK),
    E("text_size", "text_size: smallest small normal large largest (how big everything is in the window)", text_size, TSIZEK),
    B("bold_text", 0, bold),
    E("chart_colours", "chart_colours: standard, hollow (hollow up candles) or colourblind (blue/orange, hollow up)", chart_pal, CHARTK),
    E("tab_bar", "tab_bar: top or bottom", tabs_bottom, TABPOS),
    E("side_left", "side panels on wide screens: market movers you holdings watchlist crypto economy off", side_left, SIDEK),
    E("side_right", 0, side_right, SIDEK),
    E("panels", "panels: plain or boxed", boxed, PANELS),
    E("numbers", "numbers: full (1,234,567.89) or short (1.23M)", short_nums, NUMK),
    N("money_decimals", "money_decimals: 0-2", money_dec, 0, 0),
    E("price_decimals", "price_decimals: auto 0 1 2 3 4 6", price_dec, PDECK),
    E("date", "date: month (Mar 3 Y1), day (Day 45) or hidden", date_fmt, DATEK),
    B("tour", "tour: the five-step tour in your next game", tour),
    B("header_date", "header bar items", hdr_date),
    B("header_speed", 0, hdr_speed),
    B("header_cash", 0, hdr_cash),
    B("header_equity", 0, hdr_equity),
    B("header_day_pl", 0, hdr_daypl),
    B("header_return", 0, hdr_return),
    B("sound", "sound: master switch", sound),
    N("volume", "volume: 1-10", volume, 1, 0),
    B("sound_trades", 0, s_trade),
    B("sound_alerts", 0, s_alert),
    B("sound_news", "sound_news: headlines about what you hold", s_news),
    B("sound_bell", "sound_bell: closing bell each day", s_bell),
    B("sound_fills", "sound_fills: resting orders filling", s_fill),
    B("sound_bankrupt", 0, s_bankrupt),
    B("tick_week", "quiet ticks at the end of each week, month and year", s_week),
    B("tick_month", 0, s_month),
    B("tick_year", 0, s_year),
    E("cpu_mhz", "cpu_mhz: 125 150 200 250 276 300 (150 is stock; faster runs hotter and drains the battery sooner)", cpu_speed, CPUK),
    B("cpu_dynamic", "cpu_dynamic: stay at 150 and boost to cpu_mhz only when busy (fast clock, saving, loading, new worlds)", cpu_dynamic),
    E("key_repeat", "key_repeat: off slow normal fast (held arrow keys)", key_repeat, REPK),
    N("start_speed", "start_speed: 1-15 (x0.25 x0.5 x1 x1.5 x2 x3 x4 x6 x8 x12 x16 x20 x30 x50 x100)", speed, 1, 1),
    B("auto_pause", 0, autopause),
    B("options", "features (apply to the game in progress too)", f_options),
    B("crypto", 0, f_crypto),
    B("short_and_margin", 0, f_short),
    B("advanced_orders", "advanced_orders: stop, trailing stop and TWAP", f_advorders),
    B("ipos", 0, f_ipo),
    B("bankruptcies", 0, f_bankrupt),
    B("takeovers", 0, f_takeover),
    B("explain_news", "explain_news: say why prices moved after rate decisions and big days", explain),
    B("news_events", "news_events: surprise company, sector and crypto news", f_news),
    B("earnings", "earnings: quarterly reports and dividends", f_earnings),
    B("leaderboard", "leaderboard: the AI brokers tab", f_leaders),
    B("bonds", 0, f_bonds),
    B("etfs", "etfs: index funds (whole market and each sector)", f_etfs),
    B("tips", "tips: rumours, and private tips you are fined for using if you get caught", f_tips),
    B("futures", "futures: PX, oil and gold futures and currency pairs (F4)", f_futures),
    B("tax", "tax: profit tax on realized gains (rates below)", f_tax),
    N("tax_rate", "tax_rate: % on short-term gains (and dividends, interest), 0-90", tax_rate, 0, 0),
    N("tax_long_rate", "tax_long_rate: % on gains held at least tax_long_days, 0-90", tax_lt_rate, 0, 0),
    N("tax_long_days", "tax_long_days: trading days for the long-term rate (252 = a year, 0 = never)", tax_lt_days, 0, 0),
    E("tax_paid", "tax_paid: sale (as each profitable trade closes) or yearly (one bill, losses offset gains)", tax_when, TAXWK),
    B("tax_income", "tax_income: also tax dividends and cash interest", tax_income),
    B("futures_roll", "futures_roll: at expiry, roll positions into the next month instead of closing them", fut_roll),
    B("splits", "splits: off = prices run free and show as 1.2K / 3.4M", f_splits),
    E("reinvest", "reinvest: dividends buy more of what paid them: off stocks bonds all", drip, DRIPK),
    E("fees", "fees: percent, none or flat (5 per trade)", fees, FEEK),
    E("volatility", "volatility: calm normal chaotic", volatility, VOLK),
    E("start_cash", "rules for new games: start_cash 10k 25k 50k 100k 250k 1m custom", start_cash, CASHK),
    N("custom_cash", "custom_cash: starting cash when start_cash=custom, 100 to 1000000000", custom_cash, 0, 0),
    N("stocks", "world size for new games: stocks 0-128, coins 0-96 (no stocks needs 2+ coins), ai_brokers 0-64", stocks, 0, 0),
    N("coins", 0, coins, 0, 0),
    N("ai_brokers", 0, brokers, 0, 0),
    B("journal", "trade journal: journal_trades.csv, journal_events.csv, journal_daily.csv", csv_on),
    B("journal_trades", 0, csv_trades),
    B("journal_options", 0, csv_options),
    B("journal_networth", 0, csv_networth),
    B("journal_events", "journal_events: dividends, splits, bankruptcies, takeovers", csv_events),
    E("journal_write", "journal_write: day week month save (how often the files are written)", csv_every, CSVK),
};
#define NKEYS (int)(sizeof KEYS / sizeof KEYS[0])

/* one buffer for reading and writing the file: they never overlap, and RAM is
 * tight (what is left over is the heap, which number formatting needs) */
double ui_scratch[UI_SCRATCH / sizeof(double)];   /* shared: see settings.h */
#define cfg_buf ((char *)ui_scratch)

int settings_save(void) {
    if (!plat_fs_ready()) return 0;
    void *f = plat_fopen(CONFIG_FILE, 1);
    if (!f) return 0;
    char *b = cfg_buf;
    int n = snprintf(b, UI_SCRATCH, "# PicoMarket settings. Edit here or in the game (main menu > Settings).\n");
    for (int i = 0; i < NKEYS && n < (int)UI_SCRATCH - 200; i++) {
        const Key *k = &KEYS[i];
        if (k->note) n += snprintf(b + n, UI_SCRATCH - n, "# %s\n", k->note);
        int v = *k->v;
        if (k->v == &CFG.autosave) {
            if (v) n += snprintf(b + n, UI_SCRATCH - n, "autosave=%d\n", AUTOSAVE_DAYS[v]);
            else n += snprintf(b + n, UI_SCRATCH - n, "autosave=off\n");
        } else if (k->names) n += snprintf(b + n, UI_SCRATCH - n, "%s=%s\n", k->key, k->names[v]);
        else n += snprintf(b + n, UI_SCRATCH - n, "%s=%d\n", k->key, v + k->add);
    }
    if (n >= (int)UI_SCRATCH) n = (int)UI_SCRATCH - 1;
    int ok = plat_fwrite(f, b, n) == n;
    return plat_fclose(f) && ok;
}

static int yes(const char *v) { return !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "1") || !strcmp(v, "true"); }

int settings_load(void) {
    settings_defaults();
    if (!plat_fs_ready()) return 0;
    void *f = plat_fopen(CONFIG_FILE, 0);
    if (!f) return 0;
    char *buf = cfg_buf;
    int n = plat_fread(f, buf, UI_SCRATCH - 1);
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
        for (int i = 0; i < NKEYS; i++) {
            const Key *kk = &KEYS[i];
            if (strcmp(k, kk->key)) continue;
            if (kk->v == &CFG.autosave) {
                int d = atoi(v); CFG.autosave = 0;
                for (int j = 1; j < NUM_AUTOSAVE; j++) if (AUTOSAVE_DAYS[j] == d) CFG.autosave = j;
            } else if (kk->names == ONOFF) *kk->v = yes(v);
            else if (kk->names) {
                for (int j = 0; j < kk->n; j++) if (!strcmp(v, kk->names[j])) *kk->v = j;
            } else *kk->v = atoi(v) - kk->add;
            break;
        }
    }
    return 1;
}
