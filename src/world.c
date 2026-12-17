/* World generation: companies, coins, brokers, macro starting state. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "game.h"
#include "settings.h"
#include "gfx.h"

Game G;
SimEvents EV;

static const char *SECTOR_NAMES[NUM_SECTORS] = {
    "Tech", "Health", "Finance", "Energy", "Consumer", "Industrial",
    "Utilities", "RealEstate", "Materials", "Telecom",
    "Layer1", "DeFi", "Meme", "Payments", "Gaming", "Stable",
    "Gov 2Y", "Gov 10Y", "HighYield", "T-Bills", "Gov 30Y", "Inflation", "Municipal"
};
const char *sector_name(int s) { return (s >= 0 && s < NUM_SECTORS) ? SECTOR_NAMES[s] : "?"; }

static const char *STRAT_NAMES[NUM_STRATS] = {
    "value", "momentum", "meanrev", "news", "income", "macro", "hype", "whale", "index"
};
const char *strat_name(int s) { return (s >= 0 && s < NUM_STRATS) ? STRAT_NAMES[s] : "?"; }

static const char *PHASE_NAMES[NUM_PHASES] = { "Expansion", "Peak", "Contraction", "Trough", "Recovery" };
const char *phase_name(int p) { return (p >= 0 && p < NUM_PHASES) ? PHASE_NAMES[p] : "?"; }

/* name parts: deliberately generic syllables so every world is fresh */
static const char *PRE[] = {
    "Alder", "Brio", "Cobalt", "Dyna", "Ember", "Fjord", "Garnet", "Helix", "Ion", "Juno",
    "Kestrel", "Lumen", "Magna", "Nimbus", "Orbit", "Pylon", "Quill", "Rook", "Sable", "Tidal",
    "Umber", "Vanta", "Willow", "Xeno", "Yarrow", "Zephyr", "Arc", "Basalt", "Cinder", "Delta",
    "Echo", "Flint", "Granite", "Harbor", "Iris", "Jade", "Kiln", "Lattice", "Meridian", "Nova",
    "Onyx", "Prism", "Quarry", "Ridge", "Summit", "Tern", "Upland", "Vector", "Wren", "Zenith"
};
#define NPRE (int)(sizeof PRE / sizeof PRE[0])

static const char *SUF[NUM_STOCK_SECTORS][5] = {
    { "Systems", "Micro", "Software", "Robotics", "Data" },
    { "Bio", "Health", "Pharma", "Medical", "Genomics" },
    { "Bancorp", "Capital", "Financial", "Trust", "Insurance" },
    { "Energy", "Petroleum", "Solar", "Power", "Drilling" },
    { "Brands", "Foods", "Retail", "Apparel", "Goods" },
    { "Industries", "Motors", "Aero", "Machines", "Freight" },
    { "Utilities", "Electric", "Water", "Gas", "Grid" },
    { "Realty", "Properties", "Estates", "REIT", "Land" },
    { "Mining", "Steel", "Chemicals", "Metals", "Timber" },
    { "Telecom", "Networks", "Wireless", "Cable", "Fiber" },
};
static const char *COIN_PRE[] = {
    "Byte", "Moon", "Pixel", "Lumi", "Astra", "Flux", "Doge", "Nebula", "Quanta", "Hyper",
    "Pepe", "Shard", "Vault", "Glim", "Rocket", "Satori", "Tango", "Kumo", "Bonk", "Orbi",
    /* more, used when a name is already taken: big worlds have up to 95 coins */
    "Zap", "Comet", "Prime", "Echo", "Nova", "Wisp", "Krypt", "Mint", "Halo", "Rune",
    "Ziggy", "Fable", "Sonic", "Ember", "Meta", "Volt", "Yeti", "Oasis", "Pulse", "Gecko"
};
#define NCPRE 20                         /* first try: the original list, so old worlds keep their names */
#define NCPRE_ALL (int)(sizeof COIN_PRE / sizeof COIN_PRE[0])
static const char *COIN_SUF[] = { "Coin", "Chain", "Token", "Cash", "Swap", "Net", "Protocol", "Inu" };

static const char *FIRM_A[] = { "Copper", "Granite", "Blue", "North", "Silver", "Iron", "Red", "Black",
                               "Oak", "Lark", "Stone", "Clear", "High", "Bright", "Wolf", "Cedar" };
static const char *FIRM_B[] = { "line", "gate", "field", "water", "bridge", "peak", "rock", "hill",
                               "wood", "haven", "point", "brook", "crest", "ford", "mark", "vale" };
static const char *FIRM_C[] = { "Capital", "Partners", "Fund", "Asset Mgmt", "Advisors", "Group", "Holdings", "LP" };

int find_asset(const char *tk) {
    for (int i = 0; i < G.nassets; i++) {
        if (G.a[i].delisted) continue;
        const char *a = G.a[i].tk, *b = tk;
        while (*a && *b && ((*a | 0x20) == (*b | 0x20))) { a++; b++; }
        if (!*a && !*b) return i;
    }
    return -1;
}

static void make_ticker(char *out, const char *n1, const char *n2, int len) {
    char t[8]; int k = 0;
    for (int i = 0; n1[i] && k < len - 1 && i < 3; i++) t[k++] = n1[i] & ~0x20;
    if (n2) t[k++] = n2[0] & ~0x20;
    while (k < len) t[k++] = 'X';
    t[len] = 0;
    for (int tries = 0; tries < 400; tries++) {
        if (find_asset(t) < 0) break;
        t[len - 1] = 'A' + rnd_int(26);
        if (tries > 10) t[len - 2] = 'A' + rnd_int(26);
        if (tries > 100 && len > 2) t[len - 3] = 'A' + rnd_int(26);
    }
    strcpy(out, t);
}

/* sector personality: base margin, growth, vol, beta, cyclicality, payout */
static const float SEC_P[NUM_STOCK_SECTORS][6] = {
    { 0.20f, 0.14f, 0.38f, 1.25f,  0.5f, 0.10f },
    { 0.15f, 0.09f, 0.34f, 0.85f, -0.4f, 0.25f },
    { 0.22f, 0.05f, 0.26f, 1.15f,  0.7f, 0.40f },
    { 0.12f, 0.03f, 0.33f, 1.05f,  0.8f, 0.50f },
    { 0.09f, 0.05f, 0.24f, 0.90f,  0.3f, 0.40f },
    { 0.11f, 0.05f, 0.27f, 1.10f,  0.8f, 0.35f },
    { 0.13f, 0.02f, 0.17f, 0.50f, -0.8f, 0.70f },
    { 0.28f, 0.03f, 0.23f, 0.85f,  0.4f, 0.85f },
    { 0.10f, 0.03f, 0.31f, 1.15f,  0.9f, 0.35f },
    { 0.14f, 0.02f, 0.20f, 0.70f, -0.5f, 0.60f },
};

/* Bars are packed to 6 bytes (see Asset in game.h). A close moves 1/2^(k+3)
 * per step and the int16 reaches +-2^(12-k) in log terms around h_base, which
 * follows the price (bar_set moves it when needed). */
void bar_scale(Asset *a) {
    a->h_k = (uint8_t)(a->vol > 0.8f ? 8 : a->vol > 0.4f ? 9 : 10);
}

static int8_t rel8(float x, float c) {
    return x > 0 && c > 0 ? bar_rel8(logf(x / c)) : 0;
}

void bar_set(Asset *a, int i, float o, float h, float l, float c, float v) {
    if (!(c > 1e-12f)) c = 1e-12f;
    if (a->h_k < 4 || a->h_k > 10) bar_scale(a);
    float cs = bar_cscale(a), lc = logf(c);
    float q = (lc - a->h_base) * cs;
    if (q > 32000 || q < -32000) {
        /* the price has wandered off the scale: move the base to it and shift
         * the stored bars (any too far away are clipped) */
        int32_t d = (int32_t)lrintf((a->h_base - lc) * cs);
        a->h_base -= (float)d / cs;          /* d < 0 when the price rose */
        for (int k = 0; k < HIST; k++) {
            int32_t x = a->h_c[k] + d;
            a->h_c[k] = (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : x);
        }
        q = (lc - a->h_base) * cs;
    }
    a->h_c[i] = (int16_t)(q > 32767 ? 32767 : q < -32767 ? -32767 : lrintf(q));
    float cq = bar_close(a, i);           /* offsets against the stored close */
    a->h_o[i] = rel8(o, cq); a->h_h[i] = rel8(h, cq); a->h_l[i] = rel8(l, cq);
    float vq = v > 0 ? log2f(1 + v) * 6 : 0;
    a->h_v[i] = (uint8_t)(vq > 255 ? 255 : vq > 0 && vq < 1 ? 1 : lrintf(vq));
}

static void init_history(Asset *a) {
    /* back-fill 60 days of plausible history ending at today's price */
    int n = 60;
    float p = a->price;
    float sd = a->vol / sqrtf((float)DAYS_PER_YEAR);
    float closes[60];
    bar_scale(a);
    a->h_base = logf(p > 1e-12f ? p : 1e-12f);
    for (int i = n - 1; i >= 0; i--) {
        closes[i] = p;
        p = p / expf(sd * rnd_gauss() * 0.9f);
    }
    for (int i = 0; i < n; i++) {
        float c = closes[i];
        float o = i ? closes[i - 1] : c * (1 + sd * 0.3f * rnd_gauss());
        float h = fmaxf(o, c) * (1 + fabsf(rnd_gauss()) * sd * 0.4f);
        float l = fminf(o, c) * (1 - fabsf(rnd_gauss()) * sd * 0.4f);
        if (a->stable) { o = c = h = l = 1.0f; }
        bar_set(a, i, o, h, l, c, 0);
    }
}

/* index funds: one for the whole market, one for each sector with 2+ companies.
 * History is rebuilt from the holdings' own price history. */
static void make_etfs(void) {
    static const char *STK[NUM_STOCK_SECTORS] = { "XTEC", "XHLT", "XFIN", "XNRG", "XCON", "XIND", "XUTL", "XRLT", "XMAT", "XTEL" };
    G.netfs = 0;
    if (!G.nstocks) return;
    int cnt[NUM_STOCK_SECTORS] = { 0 };
    for (int i = 0; i < G.nstocks; i++) cnt[G.a[i].sector]++;
    for (int s = -1; s < NUM_STOCK_SECTORS && G.netfs < MAX_ETFS; s++) {
        if (s >= 0 && cnt[s] < 2) continue;
        Asset *e = &G.a[G.nassets];
        memset(e, 0, sizeof *e);
        e->listed_day = -1; e->div_day = -1; e->last_news = -1; e->unlock_day = e->supply_day = -1;
        e->etf = 1; e->etf_sec = (uint8_t)(s < 0 ? 255 : s);
        e->sector = (uint8_t)(s < 0 ? SEC_INDUST : s);
        if (s < 0) { strcpy(e->tk, "MKT"); strcpy(e->name, "Total Market ETF"); }
        else { strcpy(e->tk, STK[s]); snprintf(e->name, sizeof e->name, "%s Sector ETF", sector_name(s)); }
        e->shares = 3000; e->adv = 3e6f; e->spread = 0.0002f;
        e->h = 1; e->split_factor = 1;
        e->earn_off = (int16_t)(3 + G.netfs * 2);
        /* average beta, cyclicality and volatility of the holdings, weighted by value */
        double cap = 0, b = 0, c = 0, v = 0;
        for (int i = 0; i < G.nstocks; i++) {
            const Asset *a = &G.a[i];
            if (!etf_holds(e, a)) continue;
            double w = (double)a->price * a->shares;
            cap += w; b += w * a->beta; c += w * a->cyc; v += w * a->vol;
        }
        e->beta = (float)(b / cap); e->cyc = (float)(c / cap); e->vol = (float)(v / cap) * (s < 0 ? 0.45f : 0.65f);
        e->price = e->mid = e->fair = s < 0 ? 100.0f : 50.0f;
        bar_scale(e); e->h_base = logf(e->price);
        for (int k = 0; k < G.hist_n; k++) {   /* value-weighted history, scaled to today's price */
            double cv = 0;
            for (int i = 0; i < G.nstocks; i++) if (etf_holds(e, &G.a[i])) cv += (double)bar_close(&G.a[i], k) * G.a[i].shares;
            float px = (float)(e->price * cv / cap);
            float pv = k ? bar_close(e, k - 1) : px;
            bar_set(e, k, pv, fmaxf(pv, px) * 1.002f, fminf(pv, px) * 0.998f, px, 0);
        }
        e->prev_close = e->open = e->hi = e->lo = e->price;
        G.nassets++; G.netfs++;
    }
    for (int i = 0; i < G.nstocks; i++) G.a[i].etf_ref = G.a[i].price;
}

/* bond funds: price is a net asset value driven by yields (see sim.c) */
static void make_bond(Asset *a, int kind) {
    static const char *TK[MAX_BONDS] = { "GOV2", "GOV10", "HYLD", "BILL", "GOV30", "INFL", "MUNI" };
    static const char *NM[MAX_BONDS] = { "2-Year Gov Bond Fund", "10-Year Gov Bond Fund", "High-Yield Bond Fund",
                                         "3-Month T-Bill Fund", "30-Year Gov Bond Fund", "Inflation-Linked Fund", "Municipal Bond Fund" };
    static const float VOL[MAX_BONDS] = { 0.02f, 0.08f, 0.07f, 0.01f, 0.15f, 0.06f, 0.05f };
    static const float PX[MAX_BONDS] = { 100, 95, 88, 100, 80, 102, 97 };
    static const float BETA[MAX_BONDS] = { -0.1f, -0.1f, 0.3f, 0, -0.2f, -0.05f, 0.02f };
    memset(a, 0, sizeof *a);
    a->listed_day = -1; a->div_day = -1; a->last_news = -1; a->unlock_day = a->supply_day = -1;
    a->bond = 1;
    a->sector = (uint8_t)(SEC_B_GOV2 + kind);
    strcpy(a->tk, TK[kind]); strcpy(a->name, NM[kind]);
    a->vol = VOL[kind]; a->beta = BETA[kind];
    a->price = a->mid = a->fair = PX[kind];
    a->shares = 2000; a->supply = 0;
    a->adv = 2e6f; a->spread = 0.0002f;
    a->h = 1; a->split_factor = 1;
    a->earn_off = (int16_t)(kind * 3);        /* monthly payouts on different days */
}

static void make_stock(Asset *a, int sector) {
    memset(a, 0, sizeof *a);
    a->listed_day = -1;
    const char *p = PRE[rnd_int(NPRE)];
    const char *s = SUF[sector][rnd_int(5)];
    snprintf(a->name, sizeof a->name, "%s %s", p, s);
    make_ticker(a->tk, p, s, 4);
    a->sector = sector;
    const float *sp = SEC_P[sector];
    a->base_margin = sp[0] * rnd_range(0.6f, 1.4f);
    a->margin = a->base_margin;
    a->base_growth = sp[1] + rnd_range(-0.04f, 0.10f);
    if (rnd_f() < 0.15f) a->base_growth += rnd_range(0.10f, 0.30f);  /* a few high-growers */
    a->growth = a->base_growth;
    a->vol = sp[2] * rnd_range(0.75f, 1.35f) + (a->growth > 0.2f ? 0.12f : 0);
    a->beta = sp[3] * rnd_range(0.75f, 1.25f);
    a->cyc = clampf(sp[4] + rnd_range(-0.3f, 0.3f), -1, 1);
    a->payout = a->growth > 0.18f ? 0 : clampf(sp[5] * rnd_range(0.5f, 1.4f), 0, 0.95f);
    a->revenue = expf(rnd_range(logf(300), logf(60000)));
    a->debt = a->revenue * a->base_margin * rnd_range(0.0f, 4.0f);   /* 0-4x operating profit */
    a->shares = expf(rnd_range(logf(40), logf(1500)));
    a->earn_off = rnd_int(EARN_PERIOD);
    a->div_day = -1;
    a->last_news = -1;
    recompute_fair(a);
    a->price = a->mid = tick_round(a, a->fair * expf(rnd_gauss() * 0.15f));
    a->last_eps = a->revenue * a->margin / 4 / a->shares;
    a->est_eps = a->last_eps * (1 + a->growth / 4);
    a->adv = a->shares * 1e6f * rnd_range(0.003f, 0.012f);
    a->spread = clampf(0.0006f + 30.0f / (a->price * 1000.0f) + a->vol * 0.002f, 0.0004f, 0.01f);
}

static const int COIN_CATS[] = { SEC_C_L1, SEC_C_L1, SEC_C_DEFI, SEC_C_MEME, SEC_C_PAY, SEC_C_GAME, SEC_C_MEME, SEC_C_DEFI };

static void make_coin(Asset *a, int cat, int retry) {
    memset(a, 0, sizeof *a);
    a->listed_day = -1;
    a->crypto = 1;
    a->sector = cat;
    a->div_day = -1;
    a->last_news = -1;
    if (cat == SEC_C_STABLE) {
        strcpy(a->name, "PicoDollar");
        strcpy(a->tk, "PUSD");
        a->stable = 1;
        a->price = a->mid = a->fair = 1.0f;
        a->vol = 0.002f; a->beta = 0;
        a->supply = 5000; a->adoption = 5000;
        a->adv = 4e8f; a->spread = 0.0002f;
        init_history(a);
        return;
    }
    const char *p = COIN_PRE[rnd_int(retry ? NCPRE_ALL : NCPRE)];
    const char *s = COIN_SUF[rnd_int(8)];
    if (cat == SEC_C_MEME && rnd_f() < 0.6f) s = "Inu";
    snprintf(a->name, sizeof a->name, "%s%s", p, s);
    make_ticker(a->tk, p, s, 3 + (rnd_f() < 0.3f));
    float scale;
    switch (cat) {
        case SEC_C_L1:   a->vol = rnd_range(0.55f, 0.85f); a->beta = rnd_range(0.9f, 1.2f); scale = rnd_range(20000, 600000); a->growth = rnd_range(0.15f, 0.4f); break;
        case SEC_C_DEFI: a->vol = rnd_range(0.8f, 1.1f);   a->beta = rnd_range(1.1f, 1.5f); scale = rnd_range(1000, 20000);   a->growth = rnd_range(0.2f, 0.6f); break;
        case SEC_C_MEME: a->vol = rnd_range(1.2f, 1.9f);   a->beta = rnd_range(1.3f, 2.0f); scale = rnd_range(100, 8000);     a->growth = rnd_range(-0.2f, 0.4f); break;
        case SEC_C_PAY:  a->vol = rnd_range(0.6f, 0.9f);   a->beta = rnd_range(0.8f, 1.1f); scale = rnd_range(3000, 40000);   a->growth = rnd_range(0.1f, 0.3f); break;
        default:         a->vol = rnd_range(0.9f, 1.3f);   a->beta = rnd_range(1.1f, 1.6f); scale = rnd_range(500, 10000);    a->growth = rnd_range(0.1f, 0.5f); break;
    }
    a->base_growth = a->growth;
    a->adoption = scale;
    /* pick a supply so prices span tiny meme coins to big L1s */
    float target_price = cat == SEC_C_MEME ? expf(rnd_range(logf(0.0005f), logf(0.05f)))
                       : expf(rnd_range(logf(0.2f), logf(20000)));
    a->supply = a->adoption / target_price;
    a->inflation = cat == SEC_C_MEME ? rnd_range(0.0f, 0.15f) : rnd_range(0.0f, 0.06f);
    recompute_fair(a);
    a->price = a->mid = tick_round(a, a->fair * expf(rnd_gauss() * 0.25f));
    a->adv = a->supply * 1e6f * rnd_range(0.004f, 0.02f);
    a->spread = cat == SEC_C_MEME ? 0.004f : 0.0015f;
}

void broker_init(Account *b, int idx) {
    memset(b, 0, sizeof *b);
    snprintf(b->name, sizeof b->name, "%s%s %s",
             FIRM_A[rnd_int(16)], FIRM_B[rnd_int(16)], FIRM_C[rnd_int(8)]);
    b->strat = idx < NUM_STRATS ? idx : rnd_int(NUM_STRATS);
    b->active = 1;
    b->uni = UNI_STOCKS;
    if (b->strat == ST_HYPE) b->uni = UNI_CRYPTO;
    else if ((b->strat == ST_MOMENTUM || b->strat == ST_MEANREV || b->strat == ST_NEWS || b->strat == ST_WHALE) && rnd_f() < 0.35f)
        b->uni = rnd_f() < 0.5f ? UNI_CRYPTO : UNI_ALL;
    b->can_short = (b->strat == ST_VALUE || b->strat == ST_MOMENTUM || b->strat == ST_MEANREV || b->strat == ST_NEWS) && rnd_f() < 0.6f;
    b->risk = rnd_range(0.04f, 0.12f);
    if (b->strat == ST_WHALE) b->risk = rnd_range(0.25f, 0.45f);
    if (b->strat == ST_INDEX) b->risk = 0.2f;
    b->act_p = rnd_range(0.15f, 0.45f);
    b->bias_seed = rnd_f() * 1000.0f;
    b->cash = b->start = expf(rnd_range(logf(2e6f), logf(80e6f)));
    if (b->strat == ST_WHALE) b->cash = b->start = rnd_range(150e6f, 400e6f);
    b->eq_prev = b->cash;
    b->whale_target = -1;
}

static int name_taken(const char *n, int upto) {
    for (int i = 0; i < upto; i++) if (!strcmp(G.a[i].name, n)) return 1;
    return 0;
}

/* big worlds run out of word pairs: number the repeats ("Tern Pharma 2") */
static void name_unique(char *name, int size, int upto) {
    if (!name_taken(name, upto)) return;
    char base[24];
    snprintf(base, sizeof base, "%.*s", size - 6, name);
    for (int n = 2; n < 10000; n++) {
        snprintf(name, size, "%s %d", base, n);
        if (!name_taken(name, upto)) return;
    }
}

void world_new(const NewGameOpts *o) {
    undo_reset();
    memset(&G, 0, sizeof G); G.hist_len = HIST;
    G.magic = GAME_MAGIC; G.version = GAME_VERSION; G.size = sizeof G;
    G.seed = o->seed;
    G.rng = 0x9E3779B97F4A7C15ULL ^ ((uint64_t)o->seed * 0xD1B54A32D192ED03ULL);
    if (!G.rng) G.rng = 1;
    for (int i = 0; i < 8; i++) rnd_u32();
    G.next_oid = 1000;
    G.cpi = 1;

    /* macro */
    G.m.phase = PH_EXPANSION;
    G.m.phase_left = 120 + rnd_int(200);
    G.m.gdp = 0.025f; G.m.infl = 0.025f; G.m.rate = 0.035f; G.m.unemp = 0.045f;
    G.m.y2 = 0.037f; G.m.y10 = 0.042f; G.m.hy = 0.038f; G.m.hm = G.m.hc = 1;
    G.m.sentiment = 0.1f; G.m.c_sent = 0.0f; G.m.c_bull = rnd_f() < 0.5f; G.m.c_left = 60 + rnd_int(120);

    int ns = o->nstocks, nc = o->ncoins;
    if (ns > MAX_STOCKS) ns = MAX_STOCKS;
    if (ns < 0) ns = 0;
    if (nc > MAX_COINS) nc = MAX_COINS;
    if (nc < 0) nc = 0;
    if (ns == 0 && nc < 2) nc = 2;   /* something besides the stablecoin to trade */
    G.nstocks = ns;
    for (int i = 0; i < ns; i++) {
        G.nassets = i;              /* so find_asset sees earlier tickers */
        for (int tries = 0; tries < 12; tries++) {
            make_stock(&G.a[i], i % NUM_STOCK_SECTORS);
            if (!name_taken(G.a[i].name, i)) break;
        }
        name_unique(G.a[i].name, sizeof G.a[i].name, i);
        init_history(&G.a[i]);
    }
    G.nassets = ns;
    for (int i = 0; i < nc; i++) {
        int cat = i == 0 ? SEC_C_STABLE : COIN_CATS[(i - 1) % 8];
        G.nassets = ns + i;
        for (int tries = 0; tries < 12; tries++) {
            make_coin(&G.a[ns + i], cat, tries);
            if (!name_taken(G.a[ns + i].name, ns + i)) break;
        }
        name_unique(G.a[ns + i].name, sizeof G.a[ns + i].name, ns + i);
        init_history(&G.a[ns + i]);
        G.nassets = ns + i + 1;
    }
    G.nassets = ns + nc;
    /* the bond funds after the coins */
    for (int k = 0; k < MAX_BONDS; k++) {
        make_bond(&G.a[G.nassets], k);
        init_history(&G.a[G.nassets]);
        G.nassets++;
    }
    G.nbonds = MAX_BONDS;
    /* per-asset dynamics and the crypto calendar */
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        a->h = 1;
        if (!a->crypto) { a->unlock_day = a->supply_day = -1; continue; }
        a->hype = rnd_range(-0.3f, 0.3f); a->hype_up = rnd_f() < 0.5f; a->hype_left = (int16_t)(30 + rnd_int(120));
        a->unlock_day = -1; a->supply_day = -1;
        if (a->stable) continue;
        if (a->sector != SEC_C_L1 && rnd_f() < 0.7f) { a->unlock_day = (int16_t)(30 + rnd_int(150)); a->unlock_pct = (uint8_t)(3 + rnd_int(12)); }
        if (a->sector == SEC_C_L1) a->supply_day = (int16_t)(150 + rnd_int(350));          /* halving */
        else if (a->sector == SEC_C_PAY || a->sector == SEC_C_DEFI) a->supply_day = (int16_t)(20 + rnd_int(150));   /* burn */
    }
    G.hist_n = 60; G.hist_pos = 60 % HIST;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        a->prev_close = a->open = a->hi = a->lo = a->price;
    }

    /* player */
    Account *p = &G.acc[0];
    strcpy(p->name, "You");
    p->active = 1;
    p->cash = p->start = p->eq_prev = o->cash;
    G.start_cash = o->cash;
    G.peak_eq = o->cash;

    int nb = o->nbrokers > MAX_BROKERS ? MAX_BROKERS : o->nbrokers < 0 ? 0 : o->nbrokers;
    G.nbrokers = nb;
    for (int i = 1; i <= nb; i++) {
        broker_init(&G.acc[i], i - 1);
        /* a name already used gets a number (no extra random draws, so a seed
         * still makes the same world) */
        for (int n = 2, dup = 1; dup && n < 10000; n++) {
            dup = 0;
            for (int j = 1; j < i; j++) if (!strcmp(G.acc[j].name, G.acc[i].name)) dup = 1;
            if (dup) {
                char base[sizeof G.acc[i].name];
                snprintf(base, sizeof base, "%s", G.acc[i].name);
                char *sp = strrchr(base, ' ');
                if (sp && sp[1] >= '1' && sp[1] <= '9' && strspn(sp + 1, "0123456789") == strlen(sp + 1)) *sp = 0;
                snprintf(G.acc[i].name, sizeof G.acc[i].name, "%.*s %d", (int)sizeof G.acc[i].name - 4, base, n);
            }
        }
    }

    G.idx_base = (float)index_value(0);
    G.cidx_base = (float)index_value(1);
    /* back-fill the indices from the generated price history */
    for (int k = 0; k < G.hist_n; k++) {
        double sv = 0, cv = 0;
        for (int i = 0; i < G.nassets; i++) {
            const Asset *a = &G.a[i];
            if (a->stable || is_fund(a)) continue;
            if (a->crypto) cv += (double)bar_close(a, k) * a->supply; else sv += (double)bar_close(a, k) * a->shares;
        }
        G.idx_hist[k] = G.idx_base > 0 ? (float)(1000.0 * sv / G.idx_base) : 0;
        G.cidx_hist[k] = G.cidx_base > 0 ? (float)(1000.0 * cv / G.cidx_base) : 0;
        G.eq_hist[k] = o->cash;
        G.y2_hist[k] = (int16_t)lrintf(G.m.y2 * 10000); G.y10_hist[k] = (int16_t)lrintf(G.m.y10 * 10000);
    }
    index_reset();
    /* first few tickers on the watch list */
    for (int i = 0; i < 4 && i < G.nassets; i++) G.watch[G.nwatch++] = i;
    for (int i = 0; i < G.nassets; i++) G.a[i].split_factor = 1;
    split_check();
    make_etfs();
    drv_init();
    review_reset();
    bank_setup(1);

    add_news(NO_ASSET, 0, "Welcome to the Pico Exchange. Markets are open.");
}

/* a new company takes over slot i (which must be a delisted stock) */
void world_ipo_stock(int i) {
    Asset *a = &G.a[i];
    int sector = rnd_int(NUM_STOCK_SECTORS);
    a->tk[0] = 0;                      /* the old ticker is free again */
    static Asset fresh;                /* too big for the Pico stack */
    for (int tries = 0; tries < 20; tries++) {
        make_stock(&fresh, sector);
        if (find_asset(fresh.tk) < 0) break;
        sector = rnd_int(NUM_STOCK_SECTORS);
    }
    a->name[0] = 0;                    /* the old name is free again too */
    name_unique(fresh.name, sizeof fresh.name, G.nassets);
    /* young companies grow faster and swing harder */
    fresh.base_growth += rnd_range(0.03f, 0.15f);
    fresh.growth = fresh.base_growth;
    fresh.vol *= 1.25f;
    fresh.payout = 0;
    fresh.debt *= 0.5f;
    recompute_fair(&fresh);
    float ipo = tick_round(&fresh, fresh.fair * rnd_range(0.8f, 0.95f));   /* priced to pop */
    fresh.price = fresh.mid = fresh.prev_close = fresh.open = fresh.hi = fresh.lo = ipo;
    fresh.adv = fresh.shares * 1e6f * rnd_range(0.01f, 0.025f);
    fresh.spread = clampf(0.0006f + 30.0f / (ipo * 1000.0f) + fresh.vol * 0.002f, 0.0004f, 0.01f);
    bar_scale(&fresh);
    fresh.h_base = logf(ipo);
    for (int k = 0; k < HIST; k++) bar_set(&fresh, k, ipo, ipo, ipo, ipo, 0);
    fresh.listed_day = (int16_t)(G.day + 1);
    fresh.split_factor = 1;
    fresh.h = 1; fresh.unlock_day = fresh.supply_day = -1;
    fresh.earn_off = (int16_t)((EARN_PERIOD - (G.day + 40) % EARN_PERIOD) % EARN_PERIOD);   /* first report in ~40 days */
    *a = fresh;
}

/* ---------- formatting helpers ---------- */
static void commas(char *out, double v, int decimals) {
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%.*f", decimals, v < 0 ? -v : v);
    char *dot = strchr(tmp, '.');
    int intlen = dot ? (int)(dot - tmp) : (int)strlen(tmp);
    int k = 0;
    if (v < 0) out[k++] = '-';
    for (int i = 0; i < intlen; i++) {
        out[k++] = tmp[i];
        int rem = intlen - i - 1;
        if (rem > 0 && rem % 3 == 0) out[k++] = ',';
    }
    if (dot) { strcpy(out + k, dot); } else out[k] = 0;
}

/* 1.23K 4.5M 6.78B 9.1T */
/* thousand, million, billion, trillion, quadrillion, quintillion, sextillion */
static const char *const NUM_SUF[7] = { "K", "M", "B", "T", "Qa", "Qi", "Sx" };
static void shortnum(char *out, double av, int dec) {
    int k = -1;
    if (!(av < 999.5e21)) { sprintf(out, "%.2e", av); return; }   /* past sextillions, and NaN */
    while (av >= 999.5 && k < 6) { av /= 1000; k++; }
    if (k < 0) sprintf(out, "%.*f", dec, av);
    else sprintf(out, "%.*f%s", dec < 1 ? 1 : dec, av, NUM_SUF[k]);
}
/* a signed short number: 950, 12.3K, 4.56B, 7.8Qa */
void fmt_short(char *out, double v, int dec) {
    double av = v < 0 ? -v : v;
    if (v < 0) *out++ = '-';
    shortnum(out, av, dec);
}

void fmt_money(char *buf, double v) {
    double av = v < 0 ? -v : v;
    const char *sg = v < 0 ? "-" : "";
    int dec = CFG.money_dec;
    char t[32];
    if (CFG.short_nums && av >= 1000) shortnum(t, av, dec);
    else if (WIDE && av < 1e9) commas(t, av, av >= 1e5 ? 0 : dec);   /* room for the whole number */
    else if (av >= 1e9) { shortnum(t, av, 2); }
    else if (av >= 1e7) sprintf(t, "%.2fM", av / 1e6);
    else commas(t, av, av >= 1e5 ? 0 : dec);
    sprintf(buf, "%s%s%s", sg, CUR, t);
}

void fmt_price(char *buf, float p) {
    static const int FIX[] = { -1, 0, 1, 2, 3, 4, 6 };
    if (WIDE && !CFG.short_nums && p >= 1e5f && p < 1e9f) { commas(buf, p, 0); return; }
    if (p >= 1e5f || (CFG.short_nums && p >= 1e4f) || !(p == p)) { shortnum(buf, p, 2); return; }
    int fx = FIX[CFG.price_dec];
    if (fx >= 0 && p >= 1) { sprintf(buf, "%.*f", fx, p); return; }
    if (p >= 10000) sprintf(buf, "%.0f", p);
    else if (p >= 100) sprintf(buf, "%.2f", p);
    else if (p >= 1) sprintf(buf, "%.3f", p);
    else if (p >= 0.01f) sprintf(buf, "%.4f", p);
    else if (p >= 0.0001f) sprintf(buf, "%.6f", p);
    else sprintf(buf, "%.2e", p);
}

void fmt_qty(char *buf, const Asset *a, float q) {
    float aq = fabsf(q);
    if (CFG.short_nums && aq >= 10000) { shortnum(buf + (q < 0), aq, 1); if (q < 0) buf[0] = '-'; return; }
    if (aq >= 1e7f || !(aq == aq)) { shortnum(buf + (q < 0), aq, 1); if (q < 0) buf[0] = '-'; return; }
    if (aq > 0 && aq < (a->crypto ? 0.00005f : 0.0005f)) {   /* a sliver too small to print */
        sprintf(buf, "%s<%s", q < 0 ? "-" : "", a->crypto ? "0.0001" : "0.001");
        return;
    }
    if (!a->crypto && aq < 1000 && fabsf(aq - roundf(aq)) > 0.0005f) {   /* a fractional share */
        sprintf(buf, "%.3f", q);
        char *e = buf + strlen(buf) - 1;
        while (*e == '0') *e-- = 0;              /* 2.500 -> 2.5 */
        return;
    }
    if (!a->crypto || aq >= 1000) sprintf(buf, "%.0f", q);
    else if (aq >= 10) sprintf(buf, "%.2f", q);
    else sprintf(buf, "%.4f", q);
}

static const char *MONTHS[12] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
static const char *WD[5] = { "Mon","Tue","Wed","Thu","Fri" };
void fmt_date(char *buf, int day, int hour) {
    /* days before the game started (generated history) fall in year 0 */
    int y = (day >= 0 ? day / DAYS_PER_YEAR : -((-day + DAYS_PER_YEAR - 1) / DAYS_PER_YEAR)) + 1;
    int t = day - (y - 1) * DAYS_PER_YEAR;
    int mo = t / 21, dm = (t % 21) * 30 / 21 + 1;
    if (CFG.date_fmt != DATE_MONTH) {
        if (hour >= 0) sprintf(buf, "Day %d %02d:00", day + 1, 10 + hour);
        else sprintf(buf, "Day %d", day + 1);
        return;
    }
    if (hour >= 0) sprintf(buf, "%s %s %2d Y%d %02d:00", WD[((day % 5) + 5) % 5], MONTHS[mo], dm, y, 10 + hour);
    else sprintf(buf, "%s %2d Y%d", MONTHS[mo], dm, y);
}
