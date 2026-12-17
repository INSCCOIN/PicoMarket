/* PicoMarket - a stock & crypto market simulation for the ClockworkPi PicoCalc.
 * Core data model. Everything in `Game` is plain data (no pointers) so a
 * save is just a copy of the struct. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define GAME_MAGIC   0x504D4B54u   /* 'PMKT' */
#define GAME_VERSION 5

#define MAX_STOCKS   1000                /* Linux: far past the PicoCalc's 128 */
#define MAX_COINS    500                 /* including the stablecoin */
#define MAX_BONDS    7                   /* 2y, 10y government, high-yield, T-bills, 30y, inflation-linked, municipal */
#define MAX_ETFS     11                  /* whole market + one per stock sector */
#define MAX_ASSETS   (MAX_STOCKS + MAX_COINS + MAX_BONDS + MAX_ETFS)
#define MAX_BROKERS  500
#define MAX_HOLD     32                  /* positions an AI fund can hold at once */
#define MAX_ACCTS    (MAX_BROKERS + 1)   /* 0 = player */
#define NO_ASSET     0xFFFF              /* "no asset" in news, taxes and banks */
#define MAX_ORDERS   (MAX_BROKERS * 3 + 64)   /* about 0.7 open orders per fund at the peak */
#define HIST         400                 /* daily bars kept per asset (Linux: over a year) */
#define MAX_NEWS     48
#define MAX_MYLOG    120
#define MAX_TAPE     60
#define MAX_ALERTS   12
#define MAX_WATCH    12
#define MAX_OPTS     24
#define OPT_MULT     100                 /* shares per option contract */
#define OPT_CYCLE    21                  /* trading days between expiries */
#define NUM_SAVE_SLOTS 9                 /* 0 = autosave, 1..8 */
#define MAX_STOCK_PRICE 1000.0f          /* stocks split 10-for-1 above this */
#define MAX_COIN_PRICE  50000.0f         /* coins redenominate above this... */
#define MIN_COIN_PRICE  0.0001f          /* ...and below this */

#define HOURS_PER_DAY 7                  /* ticks at 10:00 .. 16:00 */
#define DAYS_PER_YEAR 252
#define MAX_DEPOSITS  6    /* older saves only: their term deposits move to bank 1 */
#define NBANKS        8
#define MAX_TLOANS    4    /* fixed-rate term loans */
#define MAX_TERM_MONTHS 360
#define DAYS_PER_MONTH 21
#define EARN_PERIOD   63

#define OWNER_PLAYER 0
#define OWNER_MM     255
#define OWNER_RETAIL 254

enum { SEC_TECH, SEC_HEALTH, SEC_FIN, SEC_ENERGY, SEC_CONSUMER, SEC_INDUST,
       SEC_UTIL, SEC_REALTY, SEC_MATERIAL, SEC_TELECOM, NUM_STOCK_SECTORS,
       SEC_C_L1 = NUM_STOCK_SECTORS, SEC_C_DEFI, SEC_C_MEME, SEC_C_PAY,
       SEC_C_GAME, SEC_C_STABLE,
       SEC_B_GOV2, SEC_B_GOV10, SEC_B_HY, SEC_B_BILL, SEC_B_GOV30, SEC_B_INFL, SEC_B_MUNI, NUM_SECTORS };

enum { SIDE_BUY, SIDE_SELL, SIDE_SHORT, SIDE_COVER };
enum { OT_MARKET, OT_LIMIT, OT_STOP, OT_TRAIL, OT_TWAP, NUM_OT };

enum { PH_EXPANSION, PH_PEAK, PH_CONTRACTION, PH_TROUGH, PH_RECOVERY, NUM_PHASES };

enum { ST_VALUE, ST_MOMENTUM, ST_MEANREV, ST_NEWS, ST_INCOME, ST_MACRO,
       ST_HYPE, ST_WHALE, ST_INDEX, NUM_STRATS };

enum { UNI_STOCKS, UNI_CRYPTO, UNI_ALL };

typedef struct {
    char  tk[6];
    char  name[22];
    uint8_t sector, crypto, stable, halted;   /* halted = ticks remaining */

    float price;        /* last trade */
    float mid;          /* market maker mid */
    float fair;         /* true fundamental value (hidden unless revealed) */
    float prev_close, open, hi, lo;
    float vol;          /* target annual volatility */
    float beta;         /* to stock market (stocks) or crypto market (coins) */
    float cyc;          /* cyclicality -1 (defensive) .. +1 (cyclical) */

    /* stock fundamentals ($ millions / millions of shares) */
    float revenue, margin, growth, shares, debt, payout;
    float base_margin, base_growth;
    float est_eps;      /* consensus estimate for next quarter */
    float last_eps;     /* last reported quarterly EPS */
    float div_amt;      /* declared dividend per share */
    int16_t div_day;    /* ex/pay day of declared dividend, -1 = none */
    int16_t earn_off;   /* reports when (day + earn_off) % EARN_PERIOD == 0 */

    /* crypto fundamentals */
    float adoption;     /* network value proxy ($M) */
    float supply;       /* coins in circulation (M) */
    float inflation;    /* annual supply growth */

    /* market microstructure */
    float spread;       /* fractional quoted spread */
    float adv;          /* average daily volume (units) */
    double mm_inv;      /* market maker inventory (units) */
    double retail_pos;  /* net units held by the unseen retail crowd */
    float mm_recent;    /* recent inventory change, drives quote skew */
    float vol_today;    /* units traded today */
    double short_int;   /* units sold short by all accounts */
    float last_ret;     /* last hourly log return, for display */
    float tmp_imp;      /* temporary price impact still to decay (log) */
    float flow;         /* net signed units traded this hour */
    int16_t last_news;  /* day of last company news, -1 none */
    float news_sig;     /* signed size of last company news */

    /* corporate life: distress, bankruptcy, IPO */
    int16_t distress;   /* days left in a debt crisis, 0 = healthy */
    int16_t listed_day; /* day of IPO, -1 = listed since the start */
    uint8_t delisted;   /* 1 = bankrupt, slot waits for the next IPO */
    uint8_t bond;       /* a bond fund: priced from yields, pays monthly */
    uint8_t unlock_pct; /* crypto: % of supply unlocking on unlock_day */
    uint8_t hype_up;    /* crypto: own hype cycle heading up (1) or down */
    int16_t relist_in;  /* days until the IPO that fills this slot */
    int16_t pead;       /* post-earnings drift still to come, log return x 10000 */
    double  split_factor; /* product of all splits so far (10 = one 10-for-1) */

    /* price dynamics */
    float h;            /* idiosyncratic variance multiplier (volatility streaks), ~1 */
    float mom;          /* momentum: smoothed recent hourly returns */
    float drift_gap;    /* slowly wandering mispricing: the anchor is fair * exp(gap) */
    /* crypto life */
    float hype;         /* this coin's own hype, -1..1 */
    int16_t hype_left;  /* days until the hype cycle turns */
    int16_t unlock_day; /* token unlock day, -1 none */
    int16_t supply_day; /* next halving (L1) or burn (payments/DeFi), -1 none */
    uint8_t etf;        /* an index fund: priced from the stocks it holds */
    uint8_t etf_sec;    /* ETF: the stock sector it tracks, 255 = whole market */
    float peg;          /* stablecoin: price - 1 (0 = on peg) */
    float etf_ref;      /* stocks: price at the last ETF valuation */
    float idx_ref;      /* price at the last index step (not saved: 0 = not yet) */

    /* daily bars, packed to 6 bytes so 242 assets fit in the Pico's RAM.
     * Closes use a scale 2^h_k set from the asset's volatility (fine steps for
     * calm assets, more room for wild coins); open/high/low are square-law so
     * small moves keep detail and gaps of up to e^±1 still fit:
     *   close = exp(h_base + h_c / 2^(h_k+3))
     *   open/high/low = close * exp(h_x * |h_x| / 16129)
     *   volume = 2^(h_v / 6) - 1
     * Use the bar_* helpers below. */
    float    h_base;
    uint8_t  h_k;
    int16_t  h_c[HIST];
    int8_t   h_o[HIST], h_h[HIST], h_l[HIST];
    uint8_t  h_v[HIST];
} Asset;

#include <math.h>
static inline float bar_cscale(const Asset *a) { return (float)(1u << (a->h_k + 3)); }
static inline float bar_close(const Asset *a, int i) { return expf(a->h_base + (float)a->h_c[i] / bar_cscale(a)); }
static inline float bar_rel(int8_t x) { return expf((float)(x * (x < 0 ? -x : x)) * (1.0f / 16129)); }
static inline int8_t bar_rel8(float r) {   /* log(x / close) -> the stored byte */
    float q = sqrtf(fabsf(r) * 16129);
    q = q > 127 ? 127 : q;
    return (int8_t)(r < 0 ? -lrintf(q) : lrintf(q));
}
static inline float bar_open(const Asset *a, int i)  { return bar_close(a, i) * bar_rel(a->h_o[i]); }
static inline float bar_hi(const Asset *a, int i)    { return bar_close(a, i) * bar_rel(a->h_h[i]); }
static inline float bar_lo(const Asset *a, int i)    { return bar_close(a, i) * bar_rel(a->h_l[i]); }
static inline float bar_vol(const Asset *a, int i)   { return a->h_v[i] ? exp2f((float)a->h_v[i] * (1.0f / 6)) - 1 : 0; }
void bar_scale(Asset *a);           /* choose h_k from the asset's volatility (when its history starts) */
void bar_set(Asset *a, int i, float o, float h, float l, float c, float v);

typedef struct {
    char   name[22];
    uint8_t strat, uni, can_short, active;
    float  risk;        /* max single-position fraction of equity */
    float  act_p;       /* chance to act each hour */
    float  bias_seed;   /* per-broker noise for fair value estimates */
    double cash;
    double start;
    double realized;
    double fees;
    uint32_t trades;
    /* AI funds hold up to MAX_HOLD positions; the player's are in G.ppos.
     * Use pos_of / avg_of / pos_put rather than these. */
    uint8_t nhold;
    uint16_t h_ai[MAX_HOLD];      /* asset of each holding */
    double  h_q[MAX_HOLD];        /* units, < 0 short */
    float   h_avg[MAX_HOLD];      /* average price */
    double eq_prev;     /* equity at previous close */
    int16_t whale_target, whale_days;
} Account;

typedef struct {
    uint32_t id;
    uint16_t owner, asset;
    uint8_t  active, side;
    uint8_t  type, gtc, twap_left, twap_n;
    float    qty;       /* remaining */
    float    price;     /* limit price (0 = none) */
    float    stop;      /* stop trigger */
    float    trail;     /* trailing fraction (0.05 = 5%) */
    float    ref;       /* trailing reference high/low */
    float    sl, tp;    /* bracket legs placed on fill */
    uint32_t oco;       /* id of the linked bracket leg, 0 = none */
    int16_t  day;       /* day placed */
} Order;

typedef struct {
    int16_t day; uint8_t hour; uint16_t asset;  /* NO_ASSET = none */
    int8_t  tone;                              /* -1 bad, 0 neutral, +1 good */
    char    text[60];
} News;

typedef struct {
    int16_t day; uint16_t asset; uint8_t hour, side, kind;   /* kind: 0 trade,1 div,2 fee,3 margin */
    float   qty, price;
    double  cash_after;
    float   pos_after;
    float   pnl;        /* realized on this fill */
} LogEntry;

typedef struct {
    int16_t day; uint16_t asset, owner; uint8_t hour, side;
    float qty, price;
} Tape;

/* a long option position held by the player */
typedef struct {
    uint16_t asset; uint8_t active, call;
    int16_t expiry;     /* trading day it expires at the close */
    int16_t pad2;
    float   strike;
    float   qty;        /* contracts */
    float   cost;       /* average premium paid per share */
} OptPos;

typedef struct {
    uint16_t asset; uint8_t active, above;
    float   price;
} Alert;

typedef struct {
    uint8_t phase;
    int16_t phase_left;   /* trading days left in phase */
    float gdp;            /* annual real growth */
    float infl;           /* annual inflation */
    float rate;           /* policy rate */
    float unemp;
    float sentiment;      /* stock market mood -1..1 */
    float y2, y10;        /* government bond yields, 2 and 10 years */
    float hy;             /* high-yield credit spread over government */
    float hm, hc;         /* market variance multipliers (streaks): stocks, crypto */
    uint8_t inverted;     /* yield curve inverted (10Y below 2Y) */
    uint8_t flash;        /* hours left of a flash crash: thin books, wide spreads */
    float exp_d;          /* the rate move markets expect at the next meeting */
    float c_sent;         /* crypto cycle -1..1 */
    uint8_t c_bull;       /* crypto regime */
    int16_t c_left;
} Macro;

/* ---- futures & currencies (deriv.c) ---- */
enum { D_PX, D_OIL, D_GOLD, D_EUR, D_GBP, D_JPY, D_AUD, NUM_DRV };
#define NUM_FUT   3              /* PX index, oil and gold futures; the rest are currency pairs */
#define DRV_HIST  60             /* daily closes kept per contract */
#define FUT_CYCLE 21             /* a contract month: expires at the close of day 20, 41, ... */
typedef struct {
    float spot;      /* underlying: PX level, $ a barrel, $ an ounce, or the exchange rate */
    float fair;      /* long-run level the spot drifts toward */
    float carry;     /* futures: yield of holding the underlying (dividends, convenience); FX: foreign policy rate */
    float diff;      /* FX: foreign-minus-US rate gap last hour, so the rate reacts when it moves */
    float prev, open, hi, lo;    /* contract price: last close and today's range */
    float base;      /* reference level of the history below */
    int16_t h[DRV_HIST];         /* daily closes as log(price / base) * 4096 */
    double qty;      /* player: contracts (futures) or base-currency units (FX); < 0 short */
    double mark;     /* price the position was last settled at (daily variation margin) */
    float avg;       /* average entry price */
    float paid;      /* carry, variation and fees since opening, for the screen */
} Drv;

/* ---- trade review (review.c): a round trip is open to flat ---- */
#define REV_SLOTS (MAX_ASSETS + NUM_DRV)
#define REV_TOP   5
typedef struct {
    char tk[8];
    int32_t t_open, t_close;     /* game hours: day * HOURS_PER_DAY + hour */
    float pnl, pct;
    int8_t side;                 /* 1 long, -1 short */
} RevTrade;

/* ---- rumours and insider tips (tips.c) ---- */
#define MAX_TIPS 6
typedef struct {
    uint16_t asset; uint8_t active, kind, insider, truth, stage;   /* stage 0 waiting, 1 under investigation */
    int8_t dir;
    int16_t reveal;              /* day the truth comes out, or the probe's decision day */
    float size;                  /* fractional price effect if true */
    double pos0;                 /* your position when the tip arrived */
    float profit;                /* what acting on it made you */
} Tip;

/* ---- scenarios and challenges (scenario.c) ---- */
enum { SK_NONE, SK_SCENARIO, SK_CHALLENGE, SK_CUSTOM };
enum { GL_REACH, GL_END, GL_INDEX, GL_SHORT, GL_RANK, GL_WINRATE, NUM_GL };
enum { SS_RUNNING, SS_WON, SS_LOST };
enum { WHY_GOAL, WHY_TIME, WHY_FLOOR, WHY_INVEST };
#define R_SHORT  1                       /* restrictions: what the goal forbids */
#define R_CRYPTO 2
#define R_OPTS   4
#define R_FUT    8
#define R_INVEST 16                      /* keep 75% of net worth invested (T-bills and the stablecoin don't count) */
#define NUM_SCEN 5
/* everything that defines a scenario or challenge: the built-in ones, coded
 * challenges and the player's own (PicoMarket/Challenges/NAME.scn or .chal).
 * Values are steps, so a share code can carry them (custom.c). */
enum { CT_SCEN, CT_CHAL };
#define CX_ANY_PHASE 7
#define CX_ANY_RATE  63                  /* rate = q * 0.25% */
#define CX_ANY_INFL  31                  /* inflation = q * 0.5% - 2% */
#define CUSTOM_NAME 24
#define CUSTOM_DESC 100
#define MAX_CUSTOM  64
typedef struct {
    char name[CUSTOM_NAME];              /* also the file name, without .scn/.chal */
    char desc[CUSTOM_DESC];
    uint8_t type;                        /* CT_SCEN or CT_CHAL */
    uint8_t ci; uint16_t ns, nc, nb;     /* starting cash step (cash_of), world size */
    uint32_t seed;
    /* starting conditions, scenarios only */
    uint8_t phase, rate, infl, curve;    /* curve: 0 as generated, 1 normal, 2 inverted */
    uint8_t cmood, distress, cpct;       /* crypto 0 as generated, 1 boom top, 2 bust; debt-laden companies; start x10% in coins */
    /* goal */
    uint8_t goal, tv, months, restr;     /* tv: goal level step (tv_target); restr: R_SHORT..R_FUT */
    uint8_t inv, flr;                    /* min invested and floor, x5% (0 = none) */
    uint16_t tried, won;                 /* records, kept in the file */
    float best;
} Custom;

typedef struct {
    uint8_t kind, id, goal, restr;       /* id: scenario 0..4; custom: 1 = started from its file */
    uint8_t state, seen, ranked, warned; /* ranked: no admin commands when it was decided; warned: under-invested at the last close */
    int16_t start_day, days;             /* the goal is decided by start_day + days */
    uint32_t code;                       /* challenge code */
    float target, floor;                 /* goal level; lose if equity falls below floor x start (0 = none) */
    float start_idx;                     /* index fund price at the start */
    double start_eq, min_eq, short_pnl, final;   /* final: the measured result */
    uint8_t why;                         /* how it was decided: WHY_* */
    uint8_t invest;                      /* R_INVEST: share that must be invested, % (0 = 75) */
    Custom def;                          /* what was started, for "save as" */
} Scn;

typedef struct {
    uint32_t magic, version, size;
    uint32_t seed;
    uint64_t rng;
    int32_t  day;
    uint8_t  hour;
    uint16_t nassets, nstocks, nbrokers;

    /* cheats & options */
    uint8_t  nomargin, freetrade, reveal, cheated;
    uint8_t  frozen;          /* admin freeze: prices stand still */
    uint8_t  nbonds;          /* bond funds, after the coins */
    uint8_t  netfs;           /* index funds, after the bonds */
    uint8_t  pad0;
    double   hdr_eq;          /* equity at save time, for the slot list */

    /* the banks (bank.c): three, each tied to a listed finance stock or an ETF */
    uint16_t bk_ai[NBANKS];             /* the asset it is tied to; NO_ASSET = unlisted */
    uint8_t  bk_kind[NBANKS];           /* BK_STOCK: it is that company; BK_ETF: it moves with that fund */
    uint8_t  bk_nm[NBANKS];             /* BK_ETF: its generated name */
    uint8_t  bk_ready;                  /* 0 = not set up yet (new world or older save) */
    float    bk_dep_off[NBANKS], bk_loan_off[NBANKS];   /* its own margin over the market rates */
    float    bk_dep_fix[NBANKS], bk_loan_fix[NBANKS];   /* admin: a fixed rate, 0 = the market's */
    double   bk_dep[NBANKS];            /* your deposit there, interest added daily */
    double   bk_line[NBANKS];           /* your credit line there: owed, floating rate */
    double   bk_earned[NBANKS];         /* interest it has paid you */
    uint8_t  tl_bank[MAX_TLOANS];       /* which bank a term loan is with */
    /* older saves: read once, then moved to bank 1 */
    double   dep_amt[MAX_DEPOSITS];
    float    dep_rate[MAX_DEPOSITS];
    int16_t  dep_start[MAX_DEPOSITS], dep_days[MAX_DEPOSITS];
    double   loan;
    double   tl_amt[MAX_TLOANS];        /* term loans: owed (interest added daily); 0 = slot free */
    float    tl_rate[MAX_TLOANS];       /* fixed for the term, a year */
    int16_t  tl_start[MAX_TLOANS], tl_days[MAX_TLOANS];
    uint8_t  tl_pay[MAX_TLOANS];        /* TP_END all at the end, TP_MONTH or TP_YEAR: equal payments */
    double   bank_int_in, bank_int_out; /* deposit interest earned, loan interest paid */
    uint8_t  credit;                    /* 1 AAA .. 7 CCC; 0 = not set yet (A) */
    uint8_t  credit_clock;              /* days since the grade last moved */
    uint8_t  loan_calls;
    uint8_t  bank_free;                 /* admin: loans charge no interest */                /* loan margin calls this game */

    Macro    m;
    Asset    a[MAX_ASSETS];
    Account  acc[MAX_ACCTS];
    Order    ord[MAX_ORDERS];
    uint32_t next_oid;

    News     news[MAX_NEWS];   int16_t news_n, news_head;
    LogEntry mylog[MAX_MYLOG]; int16_t mylog_n, mylog_head;
    Tape     tape[MAX_TAPE];   int16_t tape_n, tape_head;
    Alert    alerts[MAX_ALERTS];
    uint16_t watch[MAX_WATCH]; uint8_t nwatch;

    /* history common index (ring by hist_pos) */
    int16_t  hist_n, hist_pos, hist_len;   /* hist_len: ring size the save was written with */
    float    idx_hist[HIST], cidx_hist[HIST];
    double   eq_hist[HIST];
    int16_t  y2_hist[HIST], y10_hist[HIST];   /* yields in basis points (0.01%) */
    uint8_t  held[MAX_ASSETS][(MAX_BROKERS + 7) / 8];   /* bit w-1: AI fund w holds the asset (not saved, rebuilt on load) */
    double   ppos[MAX_ASSETS];   /* the player's positions (units, < 0 short) */
    float    pavg[MAX_ASSETS];   /* and their average prices */
    float    drip_acc[MAX_ASSETS];   /* dividends set aside to reinvest (whole-unit bond funds wait for a full unit) */
    float    idx_base, cidx_base;

    OptPos   opt[MAX_OPTS];
    uint16_t n_ipo, n_bankrupt;

    double   start_cash;
    double   peak_eq;

    Drv      d[NUM_DRV];
    int16_t  d_hist_n, d_hist_pos;

    int32_t  rv_open[REV_SLOTS];  /* when each open round trip began, -1 = flat */
    float    rv_pnl[REV_SLOTS], rv_cost[REV_SLOTS];
    uint32_t rv_n, rv_wins;
    double   rv_won, rv_lost, rv_hours;
    RevTrade rv_best[REV_TOP], rv_worst[REV_TOP], rv_recent[REV_TOP];

    Tip      tips[MAX_TIPS];
    double   fines;
    double   tax_paid, tax_carry;            /* all tax paid; losses waiting to offset gains */
    double   tax_st_year, tax_lt_year, tax_year_paid;   /* this year's net gains, and tax paid */
    uint16_t n_probes, n_fines;
    double   cpi;                            /* price level since the start (1 = day one; 0 in old saves) */
    Scn      scn;
    uint32_t checksum;
} Game;

/* events the simulation raises for the UI */
#define EV_PAUSE   1   /* stop fired, alert, margin call */
typedef struct {
    int flags;
    char msg[64];
} SimEvents;

extern Game G;
/* asset order: stocks, coins, bonds, ETFs */
static inline int n_coins(void) { return G.nassets - G.nstocks - G.nbonds - G.netfs; }
static inline int bond0(void) { return G.nassets - G.netfs - G.nbonds; }
static inline int etf0(void) { return G.nassets - G.netfs; }
static inline int is_stock(const Asset *a) { return !a->crypto && !a->bond && !a->etf; }
static inline int is_fund(const Asset *a) { return a->bond || a->etf; }

/* positions of any account: the player (0) has a full table, AI funds a few slots */
static inline int hold_slot(int who, int ai) {      /* AI fund's slot for ai, -1 = none */
    if (!((G.held[ai][(who - 1) >> 3] >> ((who - 1) & 7)) & 1)) return -1;
    const Account *c = &G.acc[who];
    for (int k = 0; k < c->nhold; k++) if (c->h_ai[k] == ai) return k;
    return -1;
}
static inline double pos_of(int who, int ai) {
    if (who == 0) return G.ppos[ai];
    int s = hold_slot(who, ai);
    return s >= 0 ? G.acc[who].h_q[s] : 0;
}
static inline float avg_of(int who, int ai) {
    if (who == 0) return G.pavg[ai];
    int s = hold_slot(who, ai);
    return s >= 0 ? G.acc[who].h_avg[s] : 0;
}
int  pos_room(int who, int ai);                      /* 1 = can hold ai (already does, or a slot is free) */
void pos_put(int who, int ai, double q, float avg);  /* set a position; 0 frees an AI fund's slot */
void acc_reindex(int who);                           /* check an AI fund's slots and rebuild its G.held bits */
extern SimEvents EV;

/* ---- rng.c ---- */
uint32_t rnd_u32(void);
float    rnd_f(void);                 /* [0,1) */
float    rnd_range(float a, float b);
int      rnd_int(int n);              /* [0,n) */
float    rnd_gauss(void);
uint32_t hash32(uint32_t x);

/* ---- deriv.c ---- */
extern float drv_oil_ret;            /* oil's log return this hour: energy stocks follow it */
extern const char *const DRV_TK[NUM_DRV];
void   drv_init(void);
void   drv_tick(void);               /* hourly, before prices move */
void   drv_day(void);                /* at the close: settle, pay carry, expire, history */
float  drv_price(int i);             /* contract price (futures) or the rate (FX) */
float  drv_fill_price(int i, int buy);
int    drv_days_left(void);          /* trading days to the futures expiry, 1..FUT_CYCLE */
double drv_pnl(int i, double q, double from, double to);   /* in dollars */
double drv_notional(int i, double q, float px);
double drv_margin(void);             /* initial margin held for all positions */
double drv_unreal(void);             /* open variation since the last settlement */
double drv_step(int i);              /* one lot: 1 contract, or 1,000 units of currency */
float  drv_us_rate(int i, int base);  /* FX: policy rate of a pair's base (1) or quote (0) currency */
int    drv_trade(int i, double q, char *msg, int msglen);   /* q < 0 sells; 1 on a fill */
void   drv_margin_check(void);
int    find_drv(const char *tk);

/* ---- tax.c ---- */
void   tax_gain(int slot, int ai, double pnl);   /* a realized gain or loss; slot as in the review */
void   tax_income(int ai, double amt);           /* dividends and interest */
double tax_due(void);                            /* this year's bill so far (pay once a year) */
void   tax_year_end(void);

/* ---- scenario.c ---- */
extern const char *const SCEN_NAME[NUM_SCEN];
extern const char *const SCEN_DESC[NUM_SCEN][4];
void   scn_start(int id);                    /* a fixed scenario: builds its world */
void   scn_challenge(uint32_t code);         /* a generated challenge: same code, same challenge */
uint32_t scn_random_code(void);
void   scn_day(void);                        /* after each close: check the goal */
void   scn_short(double pnl);                /* realized profit on a short */
const char *scn_forbids(int what);           /* R_*: reason the goal forbids it, or NULL */
void   scn_title(char *b, int len);
void   scn_goal_text(char *b, int len);
int    scn_progress(char *b, int len);       /* -1 behind, 0 neutral, 1 on track */
void   scn_restr_text(char *b, int len);
int    scn_rank(void);                       /* player's place in the league by return */
double scn_index_ret(void);
double scn_invested(void);
static inline double price_level(void) { return G.cpi > 0 ? G.cpi : 1; }                   /* share of net worth invested, for R_INVEST */
/* ---- custom.c: the player's own scenarios and challenges ---- */
double cash_of(int ci);                      /* 100, 200, 500, 1000 ... 1,000,000,000 */
int    cash_ci(double cash);
int    tv_clamp(int goal, int tv);
int    tv_step(int goal, int tv, int d);
float  tv_target(int goal, int tv);
void   tv_text(char *b, int len, int goal, int tv);
void   custom_builtin(int id, Custom *c);
void   custom_from_code(uint32_t code, Custom *c);
void   custom_default(Custom *c);
int    custom_load(const char *file, Custom *c);       /* file: "My crash.scn"; 1 ok */
int    custom_save(const Custom *c);                  /* writes Challenges/NAME.ext; 1 ok */
int    custom_exists(const Custom *c);
int    custom_delete(const Custom *c);
void   custom_file(char *b, int len, const Custom *c);   /* "Challenges/NAME.scn" */
int    custom_count(void);
int    custom_nth(int n, char *file, int len);          /* n-th file in Challenges; 1 found */
void   custom_record(const Custom *c, int won, float ret_pct);   /* tried (won < 0) or a result */
void   share_encode(const Custom *c, char *b, int len);
int    share_decode(const char *s, Custom *c);
int    name_ok_char(int ch);
void   scn_apply(const Custom *c, int kind, int id);

typedef struct { float best[NUM_SCEN]; uint16_t sdone[NUM_SCEN], stried[NUM_SCEN]; uint16_t cwon, cplayed; } Records;
extern Records REC;
void   records_load(void);

/* ---- review.c ---- */
void review_reset(void);
void review_fill(int slot, const char *tk, double old, double nw, float pnl, double expo);

/* ---- tips.c ---- */
void tips_day(void);                 /* at the close: new rumours, reveals, probes */
void news_gap(int ai, float lg, int real);   /* move a stock on news; real = its fundamentals change too (sim.c) */

/* ---- world.c ---- */
typedef struct { uint32_t seed; double cash; int nstocks, ncoins, nbrokers; } NewGameOpts;
void split_check(void);              /* keep prices inside the limits above */
void world_new(const NewGameOpts *o);
const char *sector_name(int s);
const char *strat_name(int s);
const char *phase_name(int p);
int  find_asset(const char *tk);
void world_ipo_stock(int i);

/* ---- market.c ---- */
float  ask_of(const Asset *a);
float  bid_of(const Asset *a);
float  tick_round(const Asset *a, float p);
float  lvl_size(const Asset *a);
float  lvl_step(const Asset *a);
double equity_of(int who);
double long_value(int who);
double short_value(int who);
double free_cash(int who);           /* cash not locked as short collateral */
float  fee_rate(const Asset *a);
float  lot_round(const Asset *a, float q);
float  qty_round(int who, int ai, int side, float q);  /* lot_round, but selling/covering all takes the exact holding */
/* market order / marketable limit: returns filled qty, writes avg price */
float  execute(int who, int ai, int side, float qty, float limit, float *avg_out);
float  estimate_fill(int ai, int side, float qty, float *avg_out);
uint32_t place_order(const Order *o, char *err, int errlen);
int    cancel_order(uint32_t id);
int    cancel_matching(int owner, int asset); /* asset -1 = all */
Order *find_order(uint32_t id);
float  max_affordable(int who, int ai, int side);
float  position_limit(int who, int ai, int side);
void   process_orders(void);
void   margin_check(int who);
void   undo_snapshot(int ai);        /* before each player trade (ai = the asset, -1 none) */
int    admin_undo(void);
void   undo_reset(void);              /* new or loaded game */             /* 1 = the last trade was undone */
void   log_player(int ai, int side, int kind, float qty, float price, float pnl);
void   add_tape(int who, int ai, int side, float qty, float price);
float  drip_buy(int ai, double cash);   /* reinvest: buy at the price, no fee; returns units bought */

/* ---- sim.c ---- */
void sim_tick(void);                 /* advance one hour */
void recompute_fair(Asset *a);
void add_news(int asset, int tone, const char *fmt, ...);

/* bank.c */
enum { CR_AAA = 1, CR_AA, CR_A, CR_BBB, CR_BB, CR_B, CR_CCC };
enum { BK_STOCK = 1, BK_ETF };
enum { TP_END, TP_MONTH, TP_YEAR };
const char *credit_name(int g);
int    credit_grade(void);                 /* 1..7 */
float  savings_rate(void);                 /* on free cash, a year */
const char *bank_name(int b);
float  bank_health(int b);                 /* its tied asset's 60-day return */
float  bank_stress(int b);                 /* 0 .. 0.05: what a weak bank pays and charges extra */
int    bank_lending(int b);                /* 0 = it has stopped lending */
float  bank_dep_rate(int b);               /* on deposits there, a year */
float  bank_line_rate(int b);              /* its credit line for you */
float  bank_term_rate(int b, int months);  /* a new fixed-rate loan there */
double bank_deposits(void);                /* across the banks */
double bank_debt(void);                    /* credit lines plus term loans */
double bank_debt_at(int b);
double bank_net(void);                     /* deposits less debt: part of equity */
double credit_limit(void);                 /* the most all debt may be */
double borrow_room(void);
int    bank_deposit(int b, double amt);    /* 1 = done; else a message in EV.msg */
double bank_withdraw(int b, double amt);   /* what came out */
int    bank_borrow(int b, double amt);     /* on the credit line */
int    bank_borrow_term(int b, double amt, int months, int pay);   /* slot, or -1 */
double bank_repay(int b, double amt);      /* b < 0: all banks; lines first, then term loans ending soonest */
double tloan_payment(int k);               /* the next scheduled payment, 0 if paid at the end */
int    tloan_next_due(int k);              /* trading days to it */
void   bank_setup(int fresh);              /* choose the banks; 1 = a new world */
void   bank_tie(int b, int ai);            /* tie bank b to that finance stock or ETF */
int    bank_can_tie(int ai);
void   bank_fail(int b);                   /* it collapses: insured deposits paid, debts move to its successor */
void   bank_daily(void);                   /* interest, payments, failures, the grade */
void   bank_check(void);                   /* loan margin call if needed */
void   bank_call(void);                    /* a loan margin call, now */
#define BANK_INSURED 250000.0
double index_value(int crypto);
void index_chain(void);   /* step PX and the crypto index by price moves only */
void index_reset(void);
float  bond_yield(const Asset *a);   /* yield of a bond fund */
float  bond_duration(const Asset *a);
float  rate_shock(int ai, float dy);  /* fractional value change if yields rise by dy */
void   etf_update(void);             /* revalue the index funds from their holdings */
int    etf_holds(const Asset *e, const Asset *s);   /* does ETF e hold stock s */
int    in_index(const Asset *s);     /* a stock the index funds hold */
void admin_news(int asset, int sector, int scope, float pct, const char *headline);
void force_earnings(int ai);
void force_pump(int ai, float pct);
int  admin_ipo(void);                /* fill an empty slot now; -1 none */
void force_takeover(int ai, float premium_pct);
void force_split(int ai, double f);
void force_crisis(int ai);
void admin_yield(int which, float v);   /* 0 = 2Y, 1 = 10Y, 2 = high-yield spread */
int  admin_depeg(float peg);             /* 0 = back on the peg; returns 0 if no stablecoin */
void admin_coin(int ai, int kind, float x);  /* 0 unlock x, 1 halving, 2 burn x, 3 hype = x */

/* ---- brokers.c ---- */
void brokers_tick(void);
void brokers_daily(void);
void broker_init(Account *b, int idx);
void broker_liquidate(int w);       /* sell everything at market, cancel orders */

/* ---- sim.c: corporate life ---- */
void corp_daily(void);               /* distress, bankruptcies and IPOs */
void force_bankrupt(int ai);
int  asset_listed(int ai);

/* ---- options.c ---- */
int    opt_expiry(int k);            /* k-th upcoming expiry day (k = 0..2) */
float  opt_strike(int ai, int k);    /* strike k steps from the money (k = -3..3) */
float  opt_theo(int ai, int call, float strike, int expiry);
float  opt_bid(int ai, int call, float strike, int expiry);
float  opt_ask(int ai, int call, float strike, int expiry);
int    opt_buy(int ai, int call, float strike, int expiry, float qty, char *err, int errlen);
int    opt_sell(int idx, float qty, char *err, int errlen);
double opt_value(void);              /* player's options marked at the bid */
int    opt_count(void);
float  opt_delta(int ai, int call, float strike, int expiry);
void   opt_expire(void);             /* at the close: settle what expires today */
void   opt_settle_asset(int ai, float price);   /* underlying delisted */

/* ---- save.c ---- */
/* load_game: 1 ok, 2 ok but the file was edited, 0 no save, -1 unreadable */
int  save_game(int slot);
int  load_game(int slot);
int  slot_info(int slot, int32_t *day, double *eq, uint32_t *seed);
const char *slot_file(int slot);
int  delete_save(int slot);

/* ---- sound (ui.c) ---- */
enum { SFX_BUY, SFX_SELL, SFX_OPT_BUY, SFX_OPT_SELL, SFX_ERROR, SFX_FILL, SFX_ALERT, SFX_NEWS,
       SFX_BELL, SFX_BANKRUPT, SFX_WEEK, SFX_MONTH, SFX_YEAR };
void game_sfx(int kind);
void features_changed(void);         /* settings changed: leave hidden screens */

/* ---- journal.c: journal_*.csv in the save folder ---- */
void journal_trade(int ai, int side, int kind, float qty, float price, float fee, float pnl);
void journal_option(const char *what, int ai, int call, float strike, int expiry, float qty, float price, float fee, float pnl);
void journal_event(int ai, const char *what, float amount);
void journal_note(const char *what, const char *detail, double amount);   /* bank, loan, credit, scenario */
void journal_day(void);              /* after each close */
void journal_flush(void);            /* write what is waiting to the card */

double player_fee(const Asset *a, double notional);
double opt_fee(float qty);

/* ---- util ---- */
void fmt_short(char *buf, double v, int dec);   /* 12.3K 4.56B 7.80Qa, signed */
void fmt_money(char *buf, double v);          /* $1,234.56 / $12.3M */
extern const char *CUR;                       /* currency symbol from settings */
void fmt_price(char *buf, float p);
void fmt_qty(char *buf, const Asset *a, float q);
void fmt_date(char *buf, int day, int hour);
float clampf(float x, float lo, float hi);
