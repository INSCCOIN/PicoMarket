#pragma once
#include "game.h"
#include "gfx.h"
#include "platform.h"
#include "settings.h"
#ifdef PM_TOUCH
#define CLOCK_KEY "Play"               /* what starts the clock: a button on phones */
#define SAVED_WHERE "saved on this phone"
#else
#define CLOCK_KEY "Space"
#define SAVED_WHERE "saved next to the program"
#endif

/* the tabs, on keys 1..9 and 0 */
enum { SCR_MARKET, SCR_ASSET, SCR_PORT, SCR_ORDERS, SCR_BANK, SCR_NEWS,
       SCR_LOG, SCR_MACRO, SCR_BROKERS, SCR_SAVES, NUM_SCR,
       SCR_MENU = 100, SCR_NEWGAME, SCR_SETTINGS, SCR_CHART, SCR_OPTIONS, SCR_HEAT, SCR_DERIV, SCR_SCEN, SCR_GOAL, SCR_EDIT,
       SCR_HELP, SCR_ADMIN };

enum { F_ALL, F_STOCKS, F_CRYPTO, F_BONDS, F_ETFS, F_WATCH, NUM_F };
enum { SORT_LIST, SORT_CHG, SORT_MOM, SORT_VOL, SORT_CAP, SORT_PRICE, NUM_SORT };

typedef struct {
    int screen;
    int running, speed;
    uint32_t custom_ms;     /* 0 = use the speed ladder, else real ms per game hour */
    uint32_t next_tick;
    int dirty;

    /* market list */
    int filter, sort, sort_rev, msel, mscroll;
    /* asset */
    int cur, range, candles;
    /* list screens */
    int eco_view, cal_scroll, port_an;   /* port_an: 1 analytics, 2 trade review */
    int heat_mode, heat_metric, heat_sel, dsel, dlots;
    int psel, nscroll, nfilter, lscroll, ltape, osel, bsel, hpage, ssel, ksel, hlist;
    /* menus */
    int menu_sel, ng_sel;
    NewGameOpts ng;
    int ng_cash_i;
    char ng_seed[12];
    int have_game;

    /* message line */
    char msg[64];
    int msg_col, msg_seen;
    int tour_step, tour_saved;
    int help_back, help_an;   /* where F1 came from */
    uint32_t msg_until;

    /* command line */
    int cmd_on;
    char cmd[64];
    int cmd_len;

    /* order ticket */
    int t_on, t_field;
    Order t;
    int t_edit;        /* typing a number */
    char t_buf[16];
    int t_slices;
    float t_trail_pct;
    uint32_t t_amend;  /* order id being amended */

    int last_day_autosave;

    /* settings menu */
    int set_sel, set_scroll, set_sd, set_sd_sel, set_confirm;
    /* saves screen: slot waiting for a second key to confirm */
    int confirm_slot, confirm_key;
    /* full-screen chart */
    int ch_range, ch_cursor, ch_ma, ch_back;
    int ch_span, ch_off;      /* a mouse zoom: days shown and days back from today at the right edge; 0 = the range */
    /* options chain */
    int op_exp, op_row, op_put, op_qty;
    int op_typed, op_entry;   /* op_entry: typing a quantity (Enter started it) */
    /* scenarios & challenges */
    int scn_sel, scn_scroll;
    char scn_code[32];
} UI;

extern UI U;

/* ui.c */
void ui_msg(int col, const char *fmt, ...);
int  ui_save(int slot);
void ui_goto_asset(int ai);
void draw_header(void);
void draw_chart(int x, int y, int w, int h, int ai, int days, int candles);
void draw_series(int x, int y, int w, int h, const float *ring, const double *dring, int n, int color);
void hl_row(int row, int bg);
void draw_keys(int col, int row, const char *s);   /* a key-hint line, keys as keycaps */
void ui_title(const char *title, const char *note, int note_col);   /* full-screen page title band */
int  pct_color(float v);
void fmt_pct(char *b, float v);
int  visible_assets(int *out);
int asset_hidden(const Asset *a);
int asset_color(const Asset *a);           /* ticker colour: stock, coin, bond, ETF */           /* turned off in Settings */
void step_asset(int dir, int stocks_only);   /* next listed, visible asset; stays put if none */

/* ui_screens.c */
void scr_market(void);   int key_market(int k);
void scr_asset(void);    int key_asset(int k);
void scr_port(void);     int key_port(int k);
void scr_news(void);     int key_news(int k);
void scr_log(void);      int key_log(int k);
void scr_orders(void);   int key_orders(int k);
void scr_brokers(void);  int key_brokers(int k);
void scr_macro(void);    int key_macro(int k);
void scr_saves(void);    int key_saves(int k);
void scr_help(void);
void book_side(int col, int row, int ai, int asks);
void detail_pane(int ai, int c0, int r0, int r1);   /* one asset: chart, book, news (wide screens) */   /* four levels a side, 21 columns */
/* a clickable span drawn this frame: a left click on it calls cb(id, already) */
/* the mouse over the frame: frame pixels, -1 when it is outside; drag_x0 is
 * where a left-button drag started (-1 when none) */
extern int ui_mx, ui_my, ui_drag_x0;
int ui_hover(int x, int y, int w, int h);   /* 1 when the mouse is in the box; the box is watched for redraws */
void chart_mouse_wheel(int up);            /* the big chart: zoom in or out around the mouse */
void chart_mouse_drag(int x0, int x1);     /* the big chart: zoom to the dragged span */
int  chart_mouse_in(int x, int y);
int  heat_click(int x, int y);             /* the heatmap: 1 when a tile took the click */
int  chart_export_png(void);               /* the big chart to a PNG file next to the saves */
typedef void (*HitFn)(int id);
void ui_hit(int c0, int row, int w, int id, HitFn cb);
void ui_keycap(int x, int y, int w, int key);   /* a click on [x, x+w) x one row at pixel y sends key */
int  scen_typing(void);
int  admin_typing(void);
void fund_lines(int ai, int c0, int r0, int r1);   /* an asset's fundamentals, a line each */
void help_open(int page);   /* < 0: the topic list */
void scr_admin(void); int key_admin(int k); void admin_open(void);
void actions_open(const char *verb, const char *desc);   /* the Actions menu (F12), at that command; NULL: as left */
int  menu_is_actions(void);
double ladder(double v, int d);   /* the next number on a 1-2-5 ladder, up (d>0) or down */
void scr_bank(void);
int  key_bank(int k);     int key_help(int k);
void scr_menu(void);     int key_menu(int k);
void scr_newgame(void);  int key_newgame(int k);

/* ui_extra.c: settings, full chart, options chain */
void scr_settings(void); int key_settings(int k);
void scr_chart(void);    int key_chart(int k);
void scr_options(void);  int key_options(int k);
void scr_heat(void);     int key_heat(int k);
void scr_deriv(void);    int key_deriv(int k);
void port_review(void);
int  drv_command(int side, const char *tk, const char *qs);   /* 1 if tk named a future or pair */
int  drv_close_cmd(const char *tk);
int  in_game_screen(void);
void bar_at(int ai, int k, int n, float *o, float *h, float *l, float *c);
int  bars_available(int ai);

/* ui_scen.c */
void scen_open(void);
void scr_scen(void);     int key_scen(int k);
void scr_goal(void);     int key_goal(int k);
void scr_edit(void);     int key_edit(int k);

/* ui_trade.c */
void ticket_open(int ai, int side);
int  is_trade_key(int k, int *side);
void ticket_amend(Order *o);
void ticket_draw(void);
int  ticket_key(int k);
void cmd_draw(void);
int  cmd_key(int k);
void run_command(const char *line);
int  money_arg(const char *t, double *v);   /* "5000", "$5,000", "2.5k", "1b", "3t", "1qa": 1 if a number */
#define NSPEED 15   /* the Windows build tops out at x100 */
#define SPEED_DEFAULT 4    /* x2 */
extern const char *const SPEED_TXT[NSPEED];
uint32_t speed_ms(void);
void speed_label(char *o);
void step_hours(int hours);
void cpu_boost(void);       /* heavy work ahead: run at the selected CPU speed for a while */

/* main entry points for platforms */
void ui_init(void);
void ui_frame(void);

/* touch screens (the Android build) */
extern int ui_pan;                  /* rows a finger dragged a list by; the list takes it when it draws */
void ui_touch_pan(int rows);        /* > 0 = further down the list */
int  ui_touch_snap(int *x, int *y, int r);   /* move a tap to the nearest button within r pixels; 1 = moved */
int  ui_touch_chart(int x, int y);  /* the big chart is there: drags move its cursor, pinches zoom */
int  ui_touch_busy(void);           /* still walking the selection to the tapped row */
void ui_touch_tab(int hub_key);     /* '1'..'7', '0': that tab, leaving any open entry */
void ui_touch_global(int k);        /* a clock, save, help or menu key, whatever is open */
void ui_touch_buttons(char *out, int len);   /* the keys this screen offers: "code<TAB>label" lines */
int  ui_touch_hub(void);            /* the open tab's key, or 0 on the title screens */
int  ui_touch_typing(void);         /* 1 = letters go into a line of text now */
