/* Player settings, kept in PicoMarket/settings.config on the SD card. */
#pragma once

enum { TH_DARK, TH_AMBER, TH_GREEN, TH_LIGHT, TH_CONTRAST, TH_OCEAN, TH_SYNTH, TH_PAPER,
       TH_MONO, TH_SOLAR, TH_TERMINAL, TH_FOREST, NUM_THEMES };
enum { NUM_ACCENTS = 9, NUM_START_CASH = 7, CASH_CUSTOM = 6, CUSTOM_CASH_MIN = 100, CUSTOM_CASH_MAX = 1000000000 };
enum { FEE_PCT, FEE_NONE, FEE_FLAT, NUM_FEES };
enum { VOL_CALM, VOL_NORMAL, VOL_CHAOTIC };
enum { DATE_MONTH, DATE_DAYNUM, DATE_HIDDEN };
enum { CSV_DAY, CSV_WEEK, CSV_MONTH, CSV_ONSAVE };
enum { UD_GREEN_RED, UD_RED_GREEN, UD_BLUE_ORANGE, NUM_UPDOWN };
enum { NUM_CURRENCIES = 8 };
enum { NUM_AUTOSAVE = 5 };

typedef struct {
    int autosave;        /* index into AUTOSAVE_DAYS (0 = off) */
    int save_on_menu;    /* autosave when leaving to the main menu */
    int confirm_overwrite;
    int quick_slot;      /* F5 target, 1..8 */
    int currency;
    int theme;
    int updown;
    int bold;
    int tabs_bottom;
    int boxed;
    int sound;
    int volume;          /* 1..10 */
    int speed;           /* starting clock speed 0..5 */
    int autopause;       /* pause on stops, alerts and margin calls */
    int stocks, coins, brokers;   /* world size for new games */

    /* features: 1 = on. Changes apply at once to the loaded game. */
    int f_options, f_crypto, f_short, f_advorders;
    int f_ipo, f_bankrupt, f_takeover, f_news, f_earnings, f_leaders, f_splits, f_bonds, f_etfs, f_tips, f_futures, fut_roll;
    int f_tax, tax_rate, tax_lt_rate, tax_lt_days, tax_when, tax_income;   /* profit tax: rates in %, days, 0 each sale / 1 yearly */
    /* rules */
    int fees, start_cash, volatility;
    int custom_cash;
    int drip;                     /* reinvest dividends: 0 off, 1 stocks, 2 bond funds, 3 everything */
    int chart_pal;
    int explain;
    int cpu_speed;                /* index into CPU_MHZ */
    int cpu_dynamic;
    int mview;                    /* market list: 0 compact, 1 prices, 2 value, 3 big text */
    int text_size;                /* Windows: 0 smallest .. 2 normal .. 4 largest */
    int font;                     /* 0 Spleen, 1 Tamzen, 2 Gohu, 3 Crisp */              /* run at 150 MHz, boost to cpu_speed when busy */                  /* news says why markets moved */                /* chart colours: 0 standard, 1 hollow up candles, 2 colour-blind */              /* dollars, used when start_cash is Custom */
    /* look */
    int short_nums, money_dec, price_dec, date_fmt, accent;
    int tour;                     /* the first-game tour is still to show */
    int hdr_date, hdr_speed, hdr_cash, hdr_equity, hdr_daypl, hdr_return;
    /* sounds (CFG.sound is the master switch) */
    int s_trade, s_alert, s_news, s_bell, s_fill, s_bankrupt, s_week, s_month, s_year;
    int key_repeat;      /* 0 off, 1 slow, 2 normal, 3 fast */
    /* trade journal: journal_trades/events/daily.csv */
    int csv_on, csv_trades, csv_options, csv_networth, csv_events, csv_every;
    /* side panels, on screens wider than the game (the Linux build) */
    int side_left, side_right;
} Settings;
enum { SP_MARKET, SP_MOVERS, SP_YOU, SP_HOLDINGS, SP_WATCH, SP_CRYPTO, SP_ECONOMY, SP_OFF, NUM_SIDE };
extern int plat_side_panels;   /* set by a platform with room for side panels */

extern const double START_CASH[NUM_START_CASH];
void   chart_colours(int on);    /* swap in the colour-blind chart colours (chart screen only) */
enum { NUM_CPU = 6 };
extern const int CPU_MHZ[NUM_CPU];
double start_cash_value(int i);   /* the amount for a start_cash choice (Custom = custom_cash) */
int    cash_step(int v, int d);   /* next amount on a 1-2-5 ladder */
extern int KEY_REPEAT_MS;      /* read by the platform: 0 = arrows do not repeat */

extern Settings CFG;
extern const int AUTOSAVE_DAYS[NUM_AUTOSAVE];

void settings_defaults(void);
int  settings_load(void);         /* 1 = read from the card */
int  settings_save(void);         /* 1 = written */
/* Scratch RAM shared by things that never run at the same time: reading and
 * writing settings.config, and laying out the heatmap. RAM is tight, and what
 * static data leaves over is the heap, which number formatting needs. */
#define UI_SCRATCH 65536
extern double ui_scratch[];
void settings_apply(void);        /* palette, currency, layout */

const char *theme_name(int t);
const char *updown_name(int u);
const char *currency_name(int c);
const char *currency_symbol(int c);
const char *accent_name(int a);
float vol_mult(void);          /* 0.6 calm, 1 normal, 1.7 chaotic */
