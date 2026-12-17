/* The player's own scenarios and challenges.
 *
 * Each one is a plain text file in PicoMarket/Challenges on the SD card:
 * NAME.scn for a scenario (a world with starting conditions and a goal) or
 * NAME.chal for a challenge (a world from a seed, a goal and rules). The
 * file name is the name shown in the picker. Files can be written or edited
 * on a PC; unknown keys are ignored and missing ones take their defaults.
 *
 * A share code carries everything but the name, description and records in
 * 23 letters and digits, so a scenario can be posted as text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "game.h"
#include "platform.h"
#include "settings.h"

#define DIR_NAME "Challenges"

/* ------------------------------------------------------------------ */
/* steps                                                               */

double cash_of(int ci) {
    static const int M[3] = { 1, 2, 5 };
    if (ci < 0) ci = 0;
    if (ci > 21) ci = 21;
    double v = M[ci % 3] * 100.0;
    for (int k = 0; k < ci / 3; k++) v *= 10;
    return v;
}

int cash_ci(double cash) {
    int best = 0;
    for (int i = 1; i <= 21; i++) if (fabs(log(cash_of(i) / cash)) < fabs(log(cash_of(best) / cash))) best = i;
    return best;
}

/* net worth goals: % of the starting money */
static const int16_t PCT[] = { 50, 60, 70, 75, 80, 90, 100, 105, 110, 115, 120, 125, 130, 140, 150,
                               175, 200, 250, 300, 400, 500, 750, 1000, 2000, 5000, 10000 };
#define NPCT (int)(sizeof PCT / sizeof PCT[0])

static int pct_index(int pct) {      /* nearest step */
    int best = 0;
    for (int i = 1; i < NPCT; i++) if (abs(PCT[i] - pct) < abs(PCT[best] - pct)) best = i;
    return best;
}

int tv_clamp(int goal, int tv) {
    int lo = 0, hi = 0;
    switch (goal) {
        case GL_REACH: case GL_END: lo = 0; hi = NPCT - 1; break;
        case GL_INDEX:   lo = 0; hi = 50; break;
        case GL_SHORT:   lo = 1; hi = 100; break;
        case GL_RANK:    lo = 1; hi = MAX_BROKERS < 255 ? MAX_BROKERS : 255; break;   /* tv is 8 bits */
        default:         lo = 30; hi = 90; break;
    }
    return tv < lo ? lo : tv > hi ? hi : tv;
}

int tv_step(int goal, int tv, int d) {
    return tv_clamp(goal, tv + (goal == GL_WINRATE ? 5 * d : d));
}

float tv_target(int goal, int tv) {
    tv = tv_clamp(goal, tv);
    switch (goal) {
        case GL_REACH: case GL_END: return PCT[tv] / 100.0f;
        case GL_RANK: return (float)tv;
        default: return tv / 100.0f;
    }
}

void tv_text(char *b, int len, int goal, int tv) {
    tv = tv_clamp(goal, tv);
    switch (goal) {
        case GL_REACH: case GL_END: snprintf(b, len, "%d%% of start", PCT[tv]); break;
        case GL_INDEX: snprintf(b, len, "by %d points", tv); break;
        case GL_SHORT: snprintf(b, len, "%d%% of start", tv); break;
        case GL_RANK:  snprintf(b, len, "top %d", tv); break;
        default:       snprintf(b, len, "%d%% won", tv); break;
    }
}

/* ------------------------------------------------------------------ */
/* built-in and generated definitions                                  */

void custom_default(Custom *c) {
    memset(c, 0, sizeof *c);
    c->type = CT_SCEN;
    c->ci = 9; c->ns = 40; c->nc = 12; c->nb = 16;      /* $100,000 */
    c->seed = 1 + hash32(plat_ms()) % 999999;
    c->phase = CX_ANY_PHASE; c->rate = CX_ANY_RATE; c->infl = CX_ANY_INFL;
    c->goal = GL_REACH; c->tv = (uint8_t)pct_index(150); c->months = 12;
}

void custom_builtin(int id, Custom *c) {
    static const char *const DESC[NUM_SCEN] = {
        "Hot inflation, an inverted curve and big hikes ahead. Beat the index fund, 75% invested.",
        "The top of a crypto boom, 90% of your money in coins. Keep 70% of it for a year.",
        "A recession coming and eight companies deep in debt. Make 10% on short sales in a year.",
        "Start with $1,000. Reach $100,000 within two years.",
        "24 AI funds. Finish the year in the top 3 of the league.",
    };
    custom_default(c);
    snprintf(c->name, sizeof c->name, "%s", SCEN_NAME[id]);
    snprintf(c->desc, sizeof c->desc, "%s", DESC[id]);
    c->months = 12;
    switch (id) {
        case 0:
            c->seed = 1979; c->nc = 8;
            c->phase = PH_PEAK; c->rate = 18; c->infl = 17; c->curve = 2;   /* 4.5%, 6.5% */
            c->goal = GL_INDEX; c->tv = 0; c->inv = 15;                     /* 75% invested */
            break;
        case 1:
            c->seed = 2018; c->ns = 24; c->nc = 16;
            c->cmood = 1; c->cpct = 9;
            c->goal = GL_END; c->tv = (uint8_t)pct_index(70);
            break;
        case 2:
            c->seed = 2008; c->nc = 8;
            c->phase = PH_PEAK; c->distress = 8;
            c->goal = GL_SHORT; c->tv = 10;
            break;
        case 3:
            c->seed = 1000; c->ci = 3;                                      /* $1,000 */
            c->goal = GL_REACH; c->tv = (uint8_t)pct_index(10000); c->months = 24;
            break;
        default:
            c->seed = 4848; c->nb = 24;
            c->goal = GL_RANK; c->tv = 3;
            break;
    }
}

void custom_from_code(uint32_t code, Custom *c) {
    uint32_t h = hash32(code ^ 0xC4A11E6Eu);
#define PICK(n) (int)((h = hash32(h)) % (n))
    custom_default(c);
    c->type = CT_CHAL;
    snprintf(c->name, sizeof c->name, "Challenge %06lu", (unsigned long)code);
    c->seed = hash32(h) % 1000000;
    static const int MONTHS[] = { 3, 6, 12 };
    c->months = (uint8_t)MONTHS[PICK(3)];
    float yrs = c->months / 12.0f;
    int goal;
    do goal = PICK(NUM_GL); while (goal == GL_SHORT && !CFG.f_short);
    static const float PACE[] = { 0.15f, 0.30f, 0.50f };
    float pace = PACE[PICK(3)];
    c->goal = (uint8_t)goal;
    switch (goal) {
        case GL_REACH: c->tv = (uint8_t)pct_index((int)lrintf(100 + pace * yrs * 200)); break;
        case GL_END:   c->tv = (uint8_t)pct_index((int)lrintf(100 + pace * yrs * 100)); if (PICK(2)) c->flr = 18; break;
        case GL_INDEX: c->tv = (uint8_t)lrintf(pace * 40 * yrs); break;
        case GL_SHORT: c->tv = (uint8_t)lrintf(5 + pace * 30 * yrs); break;
        case GL_RANK:  c->tv = (uint8_t)(1 + PICK(5)); break;
        default:       c->tv = (uint8_t)(50 + PICK(3) * 10); break;
    }
    if (goal != GL_END && PICK(3) == 0) c->flr = 16;          /* never below 80% */
    switch (PICK(8)) {
        case 0: if (goal != GL_SHORT) c->restr = R_SHORT; break;
        case 1: c->restr = R_CRYPTO; break;
        case 2: c->restr = R_OPTS; break;
        case 3: c->restr = R_FUT; break;
        case 4: c->restr = R_CRYPTO | R_OPTS | R_FUT; break;
        default: break;
    }
    c->tv = (uint8_t)tv_clamp(goal, c->tv);
#undef PICK
}

/* ------------------------------------------------------------------ */
/* share codes                                                         */

static const char ALPHA[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   /* no I, O, 0 or 1 */
#define CODE_CHARS 25                 /* Linux worlds; PicoCalc codes have 24, older ones 23 */
#define MID_CHARS 24
#define OLD_CHARS 23
#define CHECK_BITS 13

typedef struct { uint8_t b[16]; int pos; } Bits;
static void put(Bits *w, uint32_t v, int n) {
    for (int i = n - 1; i >= 0; i--, w->pos++)
        if ((v >> i) & 1) w->b[w->pos >> 3] |= (uint8_t)(0x80 >> (w->pos & 7));
}
static uint32_t get(Bits *r, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++, r->pos++) v = (v << 1) | ((r->b[r->pos >> 3] >> (7 - (r->pos & 7))) & 1);
    return v;
}

/* widths of the fields, in order (stocks, coins and funds took a bit more
 * when worlds grew to 128/96/64 and again for Linux; 24- and 23-character
 * codes use the older widths) */
#define NF 19
static const uint8_t W[NF]     = { 1, 20, 5, 10, 9, 9, 3, 6, 5, 2, 2, 5, 4, 3, 8, 5, 4, 5, 5 };
static const uint8_t W_MID[NF] = { 1, 20, 5, 8, 7, 7, 3, 6, 5, 2, 2, 5, 4, 3, 8, 5, 4, 5, 5 };
static const uint8_t W_OLD[NF] = { 1, 20, 5, 7, 6, 6, 3, 6, 5, 2, 2, 5, 4, 3, 8, 5, 4, 5, 5 };

static uint32_t body_check(const Bits *w, int nbytes) {
    uint32_t h = 0x5EED;
    for (int i = 0; i < nbytes; i++) h = hash32(h ^ w->b[i]);
    return h & ((1u << CHECK_BITS) - 1);
}

void share_encode(const Custom *c, char *out, int len) {
    uint32_t v[NF] = { c->type, c->seed, c->ci, c->ns, c->nc, c->nb, c->phase, c->rate, c->infl,
                       c->curve, c->cmood, c->distress, c->cpct, c->goal, c->tv, c->months, c->restr, c->inv, c->flr };
    Bits w; memset(&w, 0, sizeof w);
    for (int i = 0; i < NF; i++) put(&w, v[i] & ((1u << W[i]) - 1), W[i]);
    put(&w, body_check(&w, 14), CHECK_BITS);
    Bits r = w; r.pos = 0;
    int k = 0;
    for (int i = 0; i < CODE_CHARS && k < len - 2; i++) {
        if (i && i % 5 == 0) out[k++] = '-';
        out[k++] = ALPHA[get(&r, 5)];
    }
    out[k] = 0;
}

int share_decode(const char *s, Custom *c) {
    Bits w; memset(&w, 0, sizeof w);
    int n = 0;
    for (; *s; s++) {
        int ch = toupper((unsigned char)*s);
        if (ch == '-' || ch == ' ') continue;
        const char *p = strchr(ALPHA, ch);
        if (!p || !ch || n >= CODE_CHARS) return 0;
        put(&w, (uint32_t)(p - ALPHA), 5);
        n++;
    }
    if (n != CODE_CHARS && n != MID_CHARS && n != OLD_CHARS) return 0;
    const uint8_t *wd = n == CODE_CHARS ? W : n == MID_CHARS ? W_MID : W_OLD;
    Bits r = w; r.pos = 0;
    uint32_t v[NF];
    for (int i = 0; i < NF; i++) v[i] = get(&r, wd[i]);
    uint32_t chk = get(&r, CHECK_BITS);
    Bits body; memset(&body, 0, sizeof body);
    for (int i = 0; i < NF; i++) put(&body, v[i], wd[i]);
    if (body_check(&body, n == OLD_CHARS ? 13 : 14) != chk) return 0;
    custom_default(c);
    c->type = (uint8_t)v[0]; c->seed = v[1] % 1000000;
    c->ci = (uint8_t)(v[2] > 21 ? 21 : v[2]);
    c->ns = (uint16_t)(v[3] > MAX_STOCKS ? MAX_STOCKS : v[3]);
    c->nc = (uint16_t)(v[4] > MAX_COINS ? MAX_COINS : v[4]);
    c->nb = (uint16_t)(v[5] > MAX_BROKERS ? MAX_BROKERS : v[5]);
    c->phase = (uint8_t)(v[6] < NUM_PHASES ? v[6] : CX_ANY_PHASE);
    c->rate = (uint8_t)v[7]; c->infl = (uint8_t)v[8];
    c->curve = (uint8_t)(v[9] > 2 ? 0 : v[9]); c->cmood = (uint8_t)(v[10] > 2 ? 0 : v[10]);
    c->distress = (uint8_t)(v[11] > 16 ? 16 : v[11]); c->cpct = (uint8_t)(v[12] > 9 ? 9 : v[12]);
    c->goal = (uint8_t)(v[13] < NUM_GL ? v[13] : GL_REACH);
    c->tv = (uint8_t)tv_clamp(c->goal, (int)v[14]);
    c->months = (uint8_t)(v[15] < 1 ? 1 : v[15] > 24 ? 24 : v[15]);
    c->restr = (uint8_t)(v[16] & (R_SHORT | R_CRYPTO | R_OPTS | R_FUT));
    c->inv = (uint8_t)(v[17] > 19 ? 19 : v[17]); c->flr = (uint8_t)(v[18] > 19 ? 19 : v[18]);
    snprintf(c->name, sizeof c->name, c->type == CT_SCEN ? "Shared scenario" : "Shared challenge");
    return 1;
}

/* ------------------------------------------------------------------ */
/* files                                                               */

int name_ok_char(int ch) {
    return isalnum(ch) || ch == ' ' || ch == '-' || ch == '_' || ch == '(' || ch == ')' || ch == '!' || ch == '&';
}

void custom_file(char *b, int len, const Custom *c) {
    snprintf(b, len, DIR_NAME "/%s.%s", c->name, c->type == CT_SCEN ? "scn" : "chal");
}

static const char *const GOAL_KEY[NUM_GL] = { "reach", "finish", "index", "shorts", "rank", "winrate" };
static const char *const CURVE_KEY[3] = { "any", "normal", "inverted" };
static const char *const MOOD_KEY[3] = { "any", "boom", "bust" };

static int tv_human(int goal, int tv) {
    tv = tv_clamp(goal, tv);
    return goal == GL_REACH || goal == GL_END ? PCT[tv] : tv;
}

int custom_save(const Custom *c) {
    if (!c->name[0]) return 0;
    char fn[64]; custom_file(fn, sizeof fn, c);
    char buf[1024];                  /* on the stack: RAM is nearly full */
    int n = 0;
#define P(...) n += snprintf(buf + n, sizeof buf - n, __VA_ARGS__)
    P("# PicoMarket %s. Plain text: edit it with any editor.\n", c->type == CT_SCEN ? "scenario" : "challenge");
    P("# The file name is its name. 'any' leaves that part of the world as generated.\n");
    P("description=%s\n", c->desc);
    P("seed=%lu\ncash=%.0f\nstocks=%d\ncoins=%d\nbrokers=%d\n", (unsigned long)c->seed, cash_of(c->ci), c->ns, c->nc, c->nb);
    if (c->type == CT_SCEN) {
        P("# starting conditions\n");
        P("phase=%s\n", c->phase < NUM_PHASES ? phase_name(c->phase) : "any");
        if (c->rate == CX_ANY_RATE) P("rate=any\n"); else P("rate=%.2f\n", c->rate * 0.25);
        if (c->infl == CX_ANY_INFL) P("inflation=any\n"); else P("inflation=%.1f\n", c->infl * 0.5 - 2);
        P("yield_curve=%s\ncrypto=%s\ndebt_laden=%d\nstart_in_crypto=%d\n", CURVE_KEY[c->curve % 3], MOOD_KEY[c->cmood % 3], c->distress, c->cpct * 10);
    }
    P("# goal: reach, finish, index, shorts, rank or winrate\n");
    P("goal=%s\ntarget=%d\nmonths=%d\n", GOAL_KEY[c->goal % NUM_GL], tv_human(c->goal, c->tv), c->months);
    P("no_shorting=%d\nno_crypto=%d\nno_options=%d\nno_futures=%d\n", !!(c->restr & R_SHORT), !!(c->restr & R_CRYPTO),
      !!(c->restr & R_OPTS), !!(c->restr & R_FUT));
    P("min_invested=%d\nfloor=%d\n", c->inv * 5, c->flr * 5);
    P("# records\ntried=%u\nwon=%u\nbest=%.2f\n", c->tried, c->won, c->won ? c->best : 0.0f);
#undef P
    void *f = plat_fopen(fn, 1);
    if (!f) return 0;
    int ok = plat_fwrite(f, buf, n) == n;
    return plat_fclose(f) && ok;
}

static int lookup(const char *v, const char *const *keys, int n) {
    for (int i = 0; i < n; i++) if (!strcasecmp(v, keys[i])) return i;
    return -1;
}

int custom_load(const char *file, Custom *c) {
    const char *dot = strrchr(file, '.');
    if (!dot) return 0;
    int type = !strcasecmp(dot, ".scn") ? CT_SCEN : !strcasecmp(dot, ".chal") ? CT_CHAL : -1;
    if (type < 0 || dot - file >= CUSTOM_NAME) return 0;
    char fn[64]; snprintf(fn, sizeof fn, DIR_NAME "/%s", file);
    void *f = plat_fopen(fn, 0);
    if (!f) return 0;
    char buf[1025];
    int n = plat_fread(f, buf, sizeof buf - 1);
    plat_fclose(f);
    if (n < 0) return 0;
    buf[n] = 0;
    custom_default(c);
    c->type = (uint8_t)type;
    memcpy(c->name, file, dot - file); c->name[dot - file] = 0;
    c->seed = 1;
    int target = -1;
    for (char *line = buf, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *cr = strchr(line, '\r'); if (cr) *cr = 0;
        if (line[0] == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char *k = line, *v = eq + 1;
        int iv = atoi(v); double dv = atof(v);
        int any = !strcasecmp(v, "any");
#define K(s) (!strcasecmp(k, s))
        if (K("description")) snprintf(c->desc, sizeof c->desc, "%s", v);
        else if (K("seed")) c->seed = (uint32_t)strtoul(v, NULL, 10) % 1000000;
        else if (K("cash")) c->ci = (uint8_t)cash_ci(dv > 1 ? dv : 1);
        else if (K("stocks")) c->ns = (uint16_t)(iv < 0 ? 0 : iv > MAX_STOCKS ? MAX_STOCKS : iv);
        else if (K("coins")) c->nc = (uint16_t)(iv < 0 ? 0 : iv > MAX_COINS ? MAX_COINS : iv);
        else if (K("brokers")) c->nb = (uint16_t)(iv < 0 ? 0 : iv > MAX_BROKERS ? MAX_BROKERS : iv);
        else if (K("phase")) { int p = -1; for (int i = 0; i < NUM_PHASES; i++) if (!strcasecmp(v, phase_name(i))) p = i; c->phase = (uint8_t)(p < 0 ? CX_ANY_PHASE : p); }
        else if (K("rate")) c->rate = (uint8_t)(any ? CX_ANY_RATE : lrint(fmin(fmax(dv, 0), 15.5) / 0.25));
        else if (K("inflation")) c->infl = (uint8_t)(any ? CX_ANY_INFL : lrint((fmin(fmax(dv, -2), 13) + 2) / 0.5));
        else if (K("yield_curve")) { int x = lookup(v, CURVE_KEY, 3); c->curve = (uint8_t)(x < 0 ? 0 : x); }
        else if (K("crypto")) { int x = lookup(v, MOOD_KEY, 3); c->cmood = (uint8_t)(x < 0 ? 0 : x); }
        else if (K("debt_laden")) c->distress = (uint8_t)(iv < 0 ? 0 : iv > 16 ? 16 : iv);
        else if (K("start_in_crypto")) c->cpct = (uint8_t)(iv < 0 ? 0 : iv > 90 ? 9 : (iv + 5) / 10);
        else if (K("goal")) { int x = lookup(v, GOAL_KEY, NUM_GL); c->goal = (uint8_t)(x < 0 ? GL_REACH : x); }
        else if (K("target")) target = iv;
        else if (K("months")) c->months = (uint8_t)(iv < 1 ? 1 : iv > 24 ? 24 : iv);
        else if (K("no_shorting")) { if (iv) c->restr |= R_SHORT; }
        else if (K("no_crypto")) { if (iv) c->restr |= R_CRYPTO; }
        else if (K("no_options")) { if (iv) c->restr |= R_OPTS; }
        else if (K("no_futures")) { if (iv) c->restr |= R_FUT; }
        else if (K("min_invested")) c->inv = (uint8_t)(iv <= 0 ? 0 : iv >= 95 ? 19 : (iv + 2) / 5);
        else if (K("floor")) c->flr = (uint8_t)(iv <= 0 ? 0 : iv >= 95 ? 19 : (iv + 2) / 5);
        else if (K("tried")) c->tried = (uint16_t)iv;
        else if (K("won")) c->won = (uint16_t)iv;
        else if (K("best")) c->best = (float)dv;
#undef K
    }
    if (target >= 0) c->tv = (uint8_t)(c->goal == GL_REACH || c->goal == GL_END ? pct_index(target) : tv_clamp(c->goal, target));
    else c->tv = (uint8_t)tv_clamp(c->goal, c->tv);
    if (c->type == CT_CHAL) {      /* challenges have no starting conditions */
        c->phase = CX_ANY_PHASE; c->rate = CX_ANY_RATE; c->infl = CX_ANY_INFL;
        c->curve = c->cmood = c->distress = c->cpct = 0;
    }
    return 1;
}

int custom_exists(const Custom *c) {
    char fn[64]; custom_file(fn, sizeof fn, c);
    void *f = plat_fopen(fn, 0);
    if (!f) return 0;
    plat_fclose(f);
    return 1;
}

int custom_delete(const Custom *c) {
    char fn[64]; custom_file(fn, sizeof fn, c);
    return plat_fremove(fn);
}

static int is_custom_file(const char *f) {
    const char *dot = strrchr(f, '.');
    return dot && (!strcasecmp(dot, ".scn") || !strcasecmp(dot, ".chal")) && dot - f < CUSTOM_NAME && dot > f;
}

typedef struct { int want, seen; char *out; int len; } Nth;
static int nth_cb(const char *name, void *ctx) {
    Nth *n = ctx;
    if (!is_custom_file(name)) return 1;
    if (n->seen++ == n->want) { snprintf(n->out, n->len, "%s", name); return 0; }
    return 1;
}

int custom_count(void) {
    Nth n = { -1, 0, NULL, 0 };
    plat_dir(DIR_NAME, nth_cb, &n);
    return n.seen;
}

int custom_nth(int k, char *file, int len) {
    Nth n = { k, 0, file, len };
    file[0] = 0;
    plat_dir(DIR_NAME, nth_cb, &n);
    return file[0] != 0;
}

void custom_record(const Custom *c, int won, float ret_pct) {
    Custom r;
    char fn[40]; snprintf(fn, sizeof fn, "%s.%s", c->name, c->type == CT_SCEN ? "scn" : "chal");
    if (!custom_load(fn, &r)) return;
    if (won < 0) r.tried++;
    else if (won) { if (!r.won || ret_pct > r.best) r.best = ret_pct; r.won++; }
    custom_save(&r);
}
