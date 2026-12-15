/* Player settings, kept in PicoMarket/settings.config on the SD card. */
#pragma once

enum { TH_DARK, TH_AMBER, TH_GREEN, TH_LIGHT, TH_CONTRAST, NUM_THEMES };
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
} Settings;

extern Settings CFG;
extern const int AUTOSAVE_DAYS[NUM_AUTOSAVE];

void settings_defaults(void);
int  settings_load(void);         /* 1 = read from the card */
int  settings_save(void);         /* 1 = written */
void settings_apply(void);        /* palette, currency, layout */

const char *theme_name(int t);
const char *updown_name(int u);
const char *currency_name(int c);
const char *currency_symbol(int c);
