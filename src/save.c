/* Saved games as readable text files on the SD card (PicoMarket/saveN.txt).
 *
 *   # PicoMarket saved game
 *   format=PicoMarket-6
 *   day=212
 *   ...
 *   [asset 3]
 *   tk=NOVA
 *   price=41.37
 *   h_c=120,131,...
 *   ...
 *   checksum=1A2B3C4D
 *
 * Every field of the world is written by name from the tables below, so a
 * save can be read (and edited) with any text editor. The last line is a
 * checksum of everything above it: an edited file still loads, but the game
 * says so. Records that are all zero (unused orders, empty slots) are left
 * out, and missing keys load as zero. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "game.h"
#include "platform.h"
#include "settings.h"

#define SAVE_FORMAT "PicoMarket-6"
#define SAVE_FORMAT_V5 "PicoMarket-5"   /* older saves still load: history and */
#define SAVE_FORMAT_V4 "PicoMarket-4"   /* holdings are converted */
#define OLD_MAX_ASSETS 114              /* MAX_ASSETS in format 4 and 5 */

static int fmt_version(const char *l) {
    if (!strcmp(l, "format=" SAVE_FORMAT)) return 6;
    if (!strcmp(l, "format=" SAVE_FORMAT_V5)) return 5;
    if (!strcmp(l, "format=" SAVE_FORMAT_V4)) return 4;
    return 0;
}

enum { T_U8, T_I8, T_I16, T_U16, T_U32, T_I32, T_U64, T_F32, T_F64, T_STR };
static const uint8_t TSIZE[] = { 1, 1, 2, 2, 4, 4, 8, 4, 8, 1 };

typedef struct { const char *name; uint32_t off; uint8_t type; uint16_t n; } Fld;

#define ELEMS(S, f, t) (uint16_t)(sizeof(((S *)0)->f) / TSIZE[t])
#define F(S, f, t) { #f, offsetof(S, f), t, ELEMS(S, f, t) }
#define END { NULL, 0, 0, 0 }

static const Fld F_GAME[] = {
    F(Game, seed, T_U32), F(Game, rng, T_U64), F(Game, day, T_I32), F(Game, hour, T_U8),
    F(Game, nassets, T_U16), F(Game, nstocks, T_U16), F(Game, nbrokers, T_U16),
    F(Game, nomargin, T_U8), F(Game, freetrade, T_U8), F(Game, reveal, T_U8), F(Game, cheated, T_U8), F(Game, frozen, T_U8), F(Game, nbonds, T_U8), F(Game, netfs, T_U8),
    F(Game, next_oid, T_U32),
    F(Game, news_n, T_I16), F(Game, news_head, T_I16),
    F(Game, mylog_n, T_I16), F(Game, mylog_head, T_I16),
    F(Game, tape_n, T_I16), F(Game, tape_head, T_I16),
    F(Game, watch, T_U16), F(Game, nwatch, T_U8),
    F(Game, hist_n, T_I16), F(Game, hist_pos, T_I16), F(Game, hist_len, T_I16),
    F(Game, idx_base, T_F32), F(Game, cidx_base, T_F32),
    F(Game, start_cash, T_F64), F(Game, peak_eq, T_F64),
    F(Game, n_ipo, T_U16), F(Game, n_bankrupt, T_U16),
    F(Game, dep_amt, T_F64), F(Game, dep_rate, T_F32), F(Game, dep_start, T_I16), F(Game, dep_days, T_I16),
    F(Game, loan, T_F64), F(Game, bk_ai, T_U16), F(Game, bk_kind, T_U8), F(Game, bk_nm, T_U8), F(Game, bk_ready, T_U8),
    F(Game, bk_dep_off, T_F32), F(Game, bk_loan_off, T_F32), F(Game, bk_dep_fix, T_F32), F(Game, bk_loan_fix, T_F32),
    F(Game, bk_dep, T_F64), F(Game, bk_line, T_F64), F(Game, bk_earned, T_F64), F(Game, tl_bank, T_U8), F(Game, tl_amt, T_F64), F(Game, tl_rate, T_F32), F(Game, tl_start, T_I16), F(Game, tl_days, T_I16), F(Game, tl_pay, T_U8), F(Game, bank_int_in, T_F64), F(Game, bank_int_out, T_F64),
    F(Game, credit, T_U8), F(Game, credit_clock, T_U8), F(Game, loan_calls, T_U8), F(Game, bank_free, T_U8),
    F(Game, idx_hist, T_F32), F(Game, cidx_hist, T_F32), F(Game, eq_hist, T_F64), F(Game, y2_hist, T_I16), F(Game, y10_hist, T_I16), F(Game, ppos, T_F64), F(Game, pavg, T_F32), F(Game, drip_acc, T_F32),
    F(Game, d_hist_n, T_I16), F(Game, d_hist_pos, T_I16),
    F(Game, rv_open, T_I32), F(Game, rv_pnl, T_F32), F(Game, rv_cost, T_F32), F(Game, rv_n, T_U32), F(Game, rv_wins, T_U32),
    F(Game, rv_won, T_F64), F(Game, rv_lost, T_F64), F(Game, rv_hours, T_F64),
    F(Game, fines, T_F64), F(Game, tax_paid, T_F64), F(Game, tax_carry, T_F64), F(Game, tax_st_year, T_F64), F(Game, tax_lt_year, T_F64), F(Game, tax_year_paid, T_F64), F(Game, n_probes, T_U16), F(Game, n_fines, T_U16), F(Game, cpi, T_F64),
    END
};

static const Fld F_MACRO[] = {
    F(Macro, phase, T_U8), F(Macro, phase_left, T_I16), F(Macro, gdp, T_F32), F(Macro, infl, T_F32),
    F(Macro, rate, T_F32), F(Macro, unemp, T_F32), F(Macro, sentiment, T_F32), F(Macro, c_sent, T_F32),
    F(Macro, c_bull, T_U8), F(Macro, c_left, T_I16),
    F(Macro, y2, T_F32), F(Macro, y10, T_F32), F(Macro, hy, T_F32), F(Macro, hm, T_F32), F(Macro, hc, T_F32), F(Macro, inverted, T_U8), F(Macro, flash, T_U8), F(Macro, exp_d, T_F32),
    END
};

static const Fld F_ASSET[] = {
    F(Asset, tk, T_STR), F(Asset, name, T_STR),
    F(Asset, sector, T_U8), F(Asset, crypto, T_U8), F(Asset, stable, T_U8), F(Asset, halted, T_U8),
    F(Asset, price, T_F32), F(Asset, mid, T_F32), F(Asset, fair, T_F32),
    F(Asset, prev_close, T_F32), F(Asset, open, T_F32), F(Asset, hi, T_F32), F(Asset, lo, T_F32),
    F(Asset, vol, T_F32), F(Asset, beta, T_F32), F(Asset, cyc, T_F32),
    F(Asset, revenue, T_F32), F(Asset, margin, T_F32), F(Asset, growth, T_F32), F(Asset, shares, T_F32),
    F(Asset, debt, T_F32), F(Asset, payout, T_F32), F(Asset, base_margin, T_F32), F(Asset, base_growth, T_F32),
    F(Asset, est_eps, T_F32), F(Asset, last_eps, T_F32), F(Asset, div_amt, T_F32),
    F(Asset, div_day, T_I16), F(Asset, earn_off, T_I16),
    F(Asset, adoption, T_F32), F(Asset, supply, T_F32), F(Asset, inflation, T_F32),
    F(Asset, spread, T_F32), F(Asset, adv, T_F32), F(Asset, mm_inv, T_F64), F(Asset, retail_pos, T_F64),
    F(Asset, mm_recent, T_F32), F(Asset, vol_today, T_F32), F(Asset, short_int, T_F64),
    F(Asset, last_ret, T_F32), F(Asset, tmp_imp, T_F32), F(Asset, flow, T_F32),
    F(Asset, last_news, T_I16), F(Asset, news_sig, T_F32),
    F(Asset, distress, T_I16), F(Asset, listed_day, T_I16), F(Asset, delisted, T_U8), F(Asset, relist_in, T_I16),
    F(Asset, split_factor, T_F64),
    F(Asset, bond, T_U8), F(Asset, h, T_F32), F(Asset, mom, T_F32), F(Asset, drift_gap, T_F32),
    F(Asset, hype, T_F32), F(Asset, hype_left, T_I16), F(Asset, hype_up, T_U8),
    F(Asset, unlock_day, T_I16), F(Asset, unlock_pct, T_U8), F(Asset, supply_day, T_I16), F(Asset, peg, T_F32), F(Asset, etf_sec, T_U8), F(Asset, etf_ref, T_F32), F(Asset, pead, T_I16),
    F(Asset, h_base, T_F32), F(Asset, h_k, T_U8),
    F(Asset, h_c, T_I16), F(Asset, h_o, T_I8), F(Asset, h_h, T_I8), F(Asset, h_l, T_I8), F(Asset, h_v, T_U8),
    END
};

static const Fld F_ACCT[] = {
    F(Account, name, T_STR), F(Account, strat, T_U8), F(Account, uni, T_U8), F(Account, can_short, T_U8),
    F(Account, active, T_U8), F(Account, risk, T_F32), F(Account, act_p, T_F32), F(Account, bias_seed, T_F32),
    F(Account, cash, T_F64), F(Account, start, T_F64), F(Account, realized, T_F64), F(Account, fees, T_F64),
    F(Account, trades, T_U32), F(Account, eq_prev, T_F64),
    F(Account, whale_target, T_I16), F(Account, whale_days, T_I16),
    F(Account, nhold, T_U8), F(Account, h_ai, T_U16), F(Account, h_q, T_F64), F(Account, h_avg, T_F32),
    END
};

static const Fld F_ORDER[] = {
    F(Order, id, T_U32), F(Order, active, T_U8), F(Order, owner, T_U16), F(Order, asset, T_U16), F(Order, side, T_U8),
    F(Order, type, T_U8), F(Order, gtc, T_U8), F(Order, twap_left, T_U8), F(Order, twap_n, T_U8),
    F(Order, qty, T_F32), F(Order, price, T_F32), F(Order, stop, T_F32), F(Order, trail, T_F32),
    F(Order, ref, T_F32), F(Order, sl, T_F32), F(Order, tp, T_F32), F(Order, oco, T_U32), F(Order, day, T_I16),
    END
};

static const Fld F_NEWS[] = {
    F(News, day, T_I16), F(News, hour, T_U8), F(News, asset, T_U16), F(News, tone, T_I8), F(News, text, T_STR),
    END
};

static const Fld F_LOG[] = {
    F(LogEntry, day, T_I16), F(LogEntry, hour, T_U8), F(LogEntry, asset, T_U16), F(LogEntry, side, T_U8),
    F(LogEntry, kind, T_U8), F(LogEntry, qty, T_F32), F(LogEntry, price, T_F32),
    F(LogEntry, cash_after, T_F64), F(LogEntry, pos_after, T_F32), F(LogEntry, pnl, T_F32),
    END
};

static const Fld F_TAPE[] = {
    F(Tape, day, T_I16), F(Tape, hour, T_U8), F(Tape, asset, T_U16), F(Tape, owner, T_U16), F(Tape, side, T_U8),
    F(Tape, qty, T_F32), F(Tape, price, T_F32),
    END
};

static const Fld F_ALERT[] = {
    F(Alert, active, T_U8), F(Alert, asset, T_U16), F(Alert, above, T_U8), F(Alert, price, T_F32),
    END
};

static const Fld F_DRV[] = {
    F(Drv, spot, T_F32), F(Drv, fair, T_F32), F(Drv, carry, T_F32), F(Drv, diff, T_F32),
    F(Drv, prev, T_F32), F(Drv, open, T_F32), F(Drv, hi, T_F32), F(Drv, lo, T_F32), F(Drv, base, T_F32),
    F(Drv, h, T_I16), F(Drv, qty, T_F64), F(Drv, mark, T_F64), F(Drv, avg, T_F32), F(Drv, paid, T_F32),
    END
};

static const Fld F_REV[] = {
    F(RevTrade, tk, T_STR), F(RevTrade, t_open, T_I32), F(RevTrade, t_close, T_I32),
    F(RevTrade, pnl, T_F32), F(RevTrade, pct, T_F32), F(RevTrade, side, T_I8),
    END
};

static const Fld F_TIP[] = {
    F(Tip, active, T_U8), F(Tip, asset, T_U16), F(Tip, kind, T_U8), F(Tip, insider, T_U8), F(Tip, truth, T_U8),
    F(Tip, stage, T_U8), F(Tip, dir, T_I8), F(Tip, reveal, T_I16), F(Tip, size, T_F32), F(Tip, pos0, T_F64), F(Tip, profit, T_F32),
    END
};

static const Fld F_SCN[] = {
    F(Scn, kind, T_U8), F(Scn, id, T_U8), F(Scn, goal, T_U8), F(Scn, restr, T_U8),
    F(Scn, state, T_U8), F(Scn, seen, T_U8), F(Scn, ranked, T_U8), F(Scn, warned, T_U8),
    F(Scn, start_day, T_I16), F(Scn, days, T_I16), F(Scn, code, T_U32),
    F(Scn, target, T_F32), F(Scn, floor, T_F32), F(Scn, start_idx, T_F32),
    F(Scn, start_eq, T_F64), F(Scn, min_eq, T_F64), F(Scn, short_pnl, T_F64), F(Scn, final, T_F64), F(Scn, why, T_U8), F(Scn, invest, T_U8),
    F(Scn, def.name, T_STR), F(Scn, def.desc, T_STR), F(Scn, def.type, T_U8), F(Scn, def.ci, T_U8),
    F(Scn, def.ns, T_U8), F(Scn, def.nc, T_U8), F(Scn, def.nb, T_U8), F(Scn, def.seed, T_U32),
    F(Scn, def.phase, T_U8), F(Scn, def.rate, T_U8), F(Scn, def.infl, T_U8), F(Scn, def.curve, T_U8),
    F(Scn, def.cmood, T_U8), F(Scn, def.distress, T_U8), F(Scn, def.cpct, T_U8),
    F(Scn, def.goal, T_U8), F(Scn, def.tv, T_U8), F(Scn, def.months, T_U8), F(Scn, def.restr, T_U8),
    F(Scn, def.inv, T_U8), F(Scn, def.flr, T_U8),
    END
};

static const Fld F_OPT[] = {
    F(OptPos, active, T_U8), F(OptPos, asset, T_U16), F(OptPos, call, T_U8), F(OptPos, expiry, T_I16),
    F(OptPos, strike, T_F32), F(OptPos, qty, T_F32), F(OptPos, cost, T_F32),
    END
};

typedef struct { const char *name; const Fld *f; uint32_t base, stride; int n; } Sect;

static const Sect SECTS[] = {
    { "game",  F_GAME,  0, 0, 1 },
    { "macro", F_MACRO, offsetof(Game, m), 0, 1 },
    { "asset", F_ASSET, offsetof(Game, a), sizeof(Asset), MAX_ASSETS },
    { "account", F_ACCT, offsetof(Game, acc), sizeof(Account), MAX_ACCTS },
    { "order", F_ORDER, offsetof(Game, ord), sizeof(Order), MAX_ORDERS },
    { "news",  F_NEWS,  offsetof(Game, news), sizeof(News), MAX_NEWS },
    { "log",   F_LOG,   offsetof(Game, mylog), sizeof(LogEntry), MAX_MYLOG },
    { "tape",  F_TAPE,  offsetof(Game, tape), sizeof(Tape), MAX_TAPE },
    { "alert", F_ALERT, offsetof(Game, alerts), sizeof(Alert), MAX_ALERTS },
    { "option", F_OPT,  offsetof(Game, opt), sizeof(OptPos), MAX_OPTS },
    { "future", F_DRV,  offsetof(Game, d), sizeof(Drv), NUM_DRV },
    { "best",   F_REV,  offsetof(Game, rv_best), sizeof(RevTrade), REV_TOP },
    { "worst",  F_REV,  offsetof(Game, rv_worst), sizeof(RevTrade), REV_TOP },
    { "recent", F_REV,  offsetof(Game, rv_recent), sizeof(RevTrade), REV_TOP },
    { "tip",    F_TIP,  offsetof(Game, tips), sizeof(Tip), MAX_TIPS },
    { "goal",   F_SCN,  offsetof(Game, scn), 0, 1 },
};
#define NSECTS (int)(sizeof SECTS / sizeof SECTS[0])

/* ------------------------------------------------------------------ */
/* file names                                                          */

const char *slot_file(int slot) {
    static char b[16];
    if (slot == 0) return "autosave.txt";
    snprintf(b, sizeof b, "save%d.txt", slot);
    return b;
}

int delete_save(int slot) { return plat_fremove(slot_file(slot)); }

/* ------------------------------------------------------------------ */
/* writing                                                             */

/* the write buffer and the read line share the UI scratch area: saving and
 * loading never overlap with each other, the settings file or the heatmap */
#define WBUF ((char *)ui_scratch)
static struct { void *f; int n; uint32_t sum; int err; } W;

static void w_flush(void) {
    if (W.n && !W.err && plat_fwrite(W.f, WBUF, W.n) != W.n) W.err = 1;
    W.n = 0;
}

static void w_raw(const char *s, int len, int count) {
    for (int i = 0; i < len; i++) {
        if (W.n == UI_SCRATCH) w_flush();
        WBUF[W.n++] = s[i];
        if (count) { W.sum ^= (uint8_t)s[i]; W.sum *= 16777619u; }
    }
}
static void w_str(const char *s) { w_raw(s, (int)strlen(s), 1); }

/* shortest text that reads back to exactly the same number */
static void fmt_f32(char *b, float v) {
    for (int p = 6; p <= 9; p++) { snprintf(b, 24, "%.*g", p, (double)v); if (strtof(b, NULL) == v) return; }
}
static void fmt_f64(char *b, double v) {
    for (int p = 9; p <= 17; p += 2) { snprintf(b, 32, "%.*g", p, v); if (strtod(b, NULL) == v) return; }
    snprintf(b, 32, "%.17g", v);
}

/* integers without printf: most of a save is integers, so this is the hot path */
static void fmt_int(char *b, long long v) {
    char tmp[24]; int n = 0;
    unsigned long long u = v < 0 ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
    do { tmp[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    int k = 0;
    if (v < 0) b[k++] = '-';
    while (n) b[k++] = tmp[--n];
    b[k] = 0;
}

static void w_value(const uint8_t *p, int type) {
    char b[32];
    switch (type) {
        case T_U8:  fmt_int(b, *p); break;
        case T_I8:  fmt_int(b, *(const int8_t *)p); break;
        case T_I16: { int16_t v; memcpy(&v, p, 2); fmt_int(b, v); break; }
        case T_U16: { uint16_t v; memcpy(&v, p, 2); fmt_int(b, v); break; }
        case T_U32: { uint32_t v; memcpy(&v, p, 4); fmt_int(b, v); break; }
        case T_I32: { int32_t v; memcpy(&v, p, 4); fmt_int(b, v); break; }
        case T_U64: { uint64_t v; memcpy(&v, p, 8); snprintf(b, sizeof b, "%08lX%08lX", (unsigned long)(v >> 32), (unsigned long)(v & 0xFFFFFFFFu)); break; }
        case T_F32: { float v; memcpy(&v, p, 4); if (v == 0) strcpy(b, "0"); else fmt_f32(b, v); break; }
        case T_F64: { double v; memcpy(&v, p, 8); if (v == 0) strcpy(b, "0"); else fmt_f64(b, v); break; }
        default: b[0] = 0;
    }
    w_str(b);
}

static int all_zero(const uint8_t *p, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) if (p[i]) return 0;
    return 1;
}

static void w_record(const uint8_t *base, const Fld *f) {
    for (; f->name; f++) {
        const uint8_t *p = base + f->off;
        int sz = TSIZE[f->type];
        if (f->type != T_STR && all_zero(p, (uint32_t)sz * f->n)) continue;   /* zero is the default */
        w_str(f->name); w_str("=");
        if (f->type == T_STR) {
            char s[CUSTOM_DESC + 1]; int n = f->n < (int)sizeof s ? f->n : (int)sizeof s - 1;
            memcpy(s, p, n); s[n] = 0;
            for (char *c = s; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
            w_str(s);
        } else {
            for (int i = 0; i < f->n; i++) { if (i) w_str(","); w_value(p + i * sz, f->type); }
        }
        w_str("\n");
    }
}

int save_game(int slot) {
    if (!plat_fs_ready()) return 0;
    G.magic = GAME_MAGIC; G.version = GAME_VERSION; G.size = sizeof G;
    G.hdr_eq = equity_of(0);
    memset(&W, 0, sizeof W);
    W.sum = 2166136261u;
    W.f = plat_fopen(slot_file(slot), 1);
    if (!W.f) return 0;

    char b[96], m[24];
    w_str("# PicoMarket saved game. Plain text: read it with any editor.\n");
    w_str("# Editing it is allowed, but the game will notice and say so.\n");
    w_str("# Price history is packed: close = exp(h_base + h_c/2^(h_k+3)), open/high/low\n");
    w_str("# = close*exp(x*|x|/16129) for x = h_o|h_h|h_l, volume = 2^(h_v/6)-1.\n");
    w_str("format=" SAVE_FORMAT "\n");
    snprintf(b, sizeof b, "summary_day=%ld\n", (long)G.day); w_str(b);
    fmt_f64(m, G.hdr_eq); snprintf(b, sizeof b, "summary_equity=%s\n", m); w_str(b);
    snprintf(b, sizeof b, "summary_seed=%lu\n", (unsigned long)G.seed); w_str(b);

    for (int s = 0; s < NSECTS; s++) {
        const Sect *S = &SECTS[s];
        for (int i = 0; i < S->n; i++) {
            const uint8_t *base = (const uint8_t *)&G + S->base + (uint32_t)i * S->stride;
            if (S->n > 1) {
                if (all_zero(base, S->stride)) continue;
                snprintf(b, sizeof b, "\n[%s %d]\n", S->name, i);
            } else snprintf(b, sizeof b, "\n[%s]\n", S->name);
            w_str(b);
            w_record(base, S->f);
        }
    }
    w_str("\n");
    snprintf(b, sizeof b, "checksum=%08lX\n", (unsigned long)W.sum);
    w_raw(b, (int)strlen(b), 0);
    w_flush();
    int ok = plat_fclose(W.f) && !W.err;
    return ok ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/* reading                                                             */

static struct { void *f; char buf[1024]; int pos, len, eof; } R;
#define line ((char *)ui_scratch)
#define LINE_CAP UI_SCRATCH

/* next line without its newline; returns length, -1 at end of file.
 * Lines longer than the buffer are cut (only an edited file has those). */
static int r_line(uint32_t *sum) {
    int n = 0, got = 0;
    for (;;) {
        if (R.pos >= R.len) {
            if (R.eof) break;
            R.len = plat_fread(R.f, R.buf, sizeof R.buf); R.pos = 0;
            if (R.len <= 0) { R.eof = 1; R.len = 0; break; }
        }
        char c = R.buf[R.pos++];
        got = 1;
        if (c == '\n') break;
        if (n < LINE_CAP - 1) line[n++] = c;
    }
    line[n] = 0;
    if (!got) return -1;
    if (sum && strncmp(line, "checksum=", 9) != 0) {
        for (int i = 0; i < n; i++) { *sum ^= (uint8_t)line[i]; *sum *= 16777619u; }
        *sum ^= '\n'; *sum *= 16777619u;
    }
    return n;
}

static int r_open(int slot) {
    memset(&R, 0, sizeof R);
    R.f = plat_fopen(slot_file(slot), 0);
    return R.f != NULL;
}
static void r_close(void) { if (R.f) plat_fclose(R.f); R.f = NULL; }

static void set_value(uint8_t *p, int type, const char *s) {
    switch (type) {
        case T_U8:  *p = (uint8_t)strtoul(s, NULL, 10); break;
        case T_I8:  *(int8_t *)p = (int8_t)strtol(s, NULL, 10); break;
        case T_I16: { int16_t v = (int16_t)strtol(s, NULL, 10); memcpy(p, &v, 2); break; }
        case T_U16: { uint16_t v = (uint16_t)strtoul(s, NULL, 10); memcpy(p, &v, 2); break; }
        case T_U32: { uint32_t v = (uint32_t)strtoul(s, NULL, 10); memcpy(p, &v, 4); break; }
        case T_I32: { int32_t v = (int32_t)strtol(s, NULL, 10); memcpy(p, &v, 4); break; }
        case T_U64: {
            char hi[9] = {0}; size_t l = strlen(s); memcpy(hi, s, l < 8 ? l : 8);
            uint64_t v = ((uint64_t)strtoul(hi, NULL, 16) << 32) | strtoul(s + (strlen(s) > 8 ? 8 : strlen(s)), NULL, 16);
            memcpy(p, &v, 8); break;
        }
        case T_F32: { float v = strtof(s, NULL); memcpy(p, &v, 4); break; }
        case T_F64: { double v = strtod(s, NULL); memcpy(p, &v, 8); break; }
    }
}

/* ---------- older formats, converted as they are read ----------
 * Format 4 kept history as floats (h_open, h_hi, h_lo, h_close, h_vol),
 * format 5 as h_c = log(close)*65536, h_o/h_h/h_l = log(x/close)*4096 and
 * h_v = log2(1+vol)*1024. Both kept every account's positions in dense pos and
 * avg arrays of OLD_MAX_ASSETS. Each value is converted straight into place:
 * there is no RAM to spare for a copy. */
static int ver;                          /* format of the file being read */

/* next number of a comma-separated list; 0 once the list runs out */
static double next_num(const char **v) {
    if (!**v) return 0;
    double x = strtod(*v, NULL);
    while (**v && **v != ',') (*v)++;
    if (**v == ',') (*v)++;
    return x;
}

static int16_t clamp16(double x) { return (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : lrint(x)); }

static void old_scale(Asset *a) {
    if (a->h_k >= 4 && a->h_k <= 10) return;
    bar_scale(a);
    a->h_base = logf(a->price > 0 ? a->price : 1);
}

static int load_old_history(Asset *a, const char *key, const char *val) {
    static const char *KEYS[] = { "h_c", "h_o", "h_h", "h_l", "h_v", "h_open", "h_hi", "h_lo", "h_close", "h_vol" };
    if (ver >= 6) return 0;
    int hist = 0;
    for (int j = 0; j < 10; j++) if (!strcmp(key, KEYS[j])) hist = 1;
    if (!hist) return 0;
    old_scale(a);                        /* price and vol come earlier in the record */
    float cs = bar_cscale(a);
    if (ver == 5) {
        int8_t *rel = !strcmp(key, "h_o") ? a->h_o : !strcmp(key, "h_h") ? a->h_h : !strcmp(key, "h_l") ? a->h_l : NULL;
        if (!strcmp(key, "h_c")) {
            for (int i = 0; i < HIST; i++) a->h_c[i] = clamp16((next_num(&val) / 65536 - a->h_base) * cs);
            return 1;
        }
        if (rel) { for (int i = 0; i < HIST; i++) rel[i] = bar_rel8((float)(next_num(&val) / 4096)); return 1; }
        if (!strcmp(key, "h_v")) {
            for (int i = 0; i < HIST; i++) {
                double q = next_num(&val) * 6 / 1024;
                a->h_v[i] = (uint8_t)(q <= 0 ? 0 : q < 1 ? 1 : q > 255 ? 255 : lrint(q));
            }
            return 1;
        }
        return 0;
    }
    /* format 4: the open/high/low came before the close, so they are rebuilt
     * from the closes (each bar opens at the close before) */
    if (!strcmp(key, "h_open") || !strcmp(key, "h_hi") || !strcmp(key, "h_lo")) return 1;
    if (!strcmp(key, "h_close")) {
        float prev = 0;
        for (int i = 0; i < HIST; i++) {
            float c = (float)next_num(&val);
            if (!(c > 0)) c = expf(a->h_base);
            float o = prev > 0 ? prev : c;
            uint8_t v = a->h_v[i];
            bar_set(a, i, o, fmaxf(o, c), fminf(o, c), c, 0);
            a->h_v[i] = v;
            prev = c;
        }
        return 1;
    }
    if (!strcmp(key, "h_vol")) {
        for (int i = 0; i < HIST; i++) {
            double x = next_num(&val), q = x > 0 ? log2(1 + x) * 6 : 0;
            a->h_v[i] = (uint8_t)(q <= 0 ? 0 : q < 1 ? 1 : q > 255 ? 255 : lrint(q));
        }
        return 1;
    }
    return 0;
}

static int load_old_holdings(int w, const char *key, const char *val) {
    if (ver >= 6 || w < 0 || w >= MAX_ACCTS) return 0;
    if (!strcmp(key, "pos")) {
        for (int i = 0; i < OLD_MAX_ASSETS && *val; i++) {
            double q = next_num(&val);
            if (w == 0) { G.ppos[i] = q; continue; }
            if (q == 0) continue;
            /* a fund keeps its MAX_HOLD biggest positions; the rest are sold at today's price */
            Account *b = &G.acc[w];
            if (!pos_room(w, i)) {
                int lo = 0;
                for (int k = 1; k < b->nhold; k++)
                    if (fabs(b->h_q[k] * G.a[b->h_ai[k]].price) < fabs(b->h_q[lo] * G.a[b->h_ai[lo]].price)) lo = k;
                if (fabs(q * G.a[i].price) <= fabs(b->h_q[lo] * G.a[b->h_ai[lo]].price)) { b->cash += q * G.a[i].price; continue; }
                b->cash += b->h_q[lo] * G.a[b->h_ai[lo]].price;
                pos_put(w, b->h_ai[lo], 0, 0);
            }
            pos_put(w, i, q, 0);
        }
        return 1;
    }
    if (!strcmp(key, "avg")) {
        for (int i = 0; i < OLD_MAX_ASSETS && *val; i++) {
            float x = (float)next_num(&val);
            if (w == 0) G.pavg[i] = x;
            else { int s = hold_slot(w, i); if (s >= 0) G.acc[w].h_avg[s] = x; }
        }
        return 1;
    }
    return 0;
}

static void load_field(uint8_t *base, const Fld *f, const char *val) {
    uint8_t *p = base + f->off;
    if (f->type == T_STR) {
        memset(p, 0, f->n);
        strncpy((char *)p, val, f->n - 1);
        return;
    }
    int sz = TSIZE[f->type];
    for (int i = 0; i < f->n && *val; i++) {
        char item[40]; int k = 0;
        while (*val && *val != ',' && k < (int)sizeof item - 1) item[k++] = *val++;
        item[k] = 0;
        while (*val && *val != ',') val++;
        if (*val == ',') val++;
        set_value(p + i * sz, f->type, item);
    }
}

/* keep indices in range whatever the file says */
static void sanitize(void) {
    if (G.nstocks > MAX_STOCKS) G.nstocks = MAX_STOCKS;
    if (G.nassets > MAX_ASSETS) G.nassets = MAX_ASSETS;
    if (G.nassets < G.nstocks) G.nassets = G.nstocks;
    {   /* saves from before the yield history: fill it with today's yields */
        int any = 0;
        for (int k = 0; k < HIST; k++) if (G.y2_hist[k] || G.y10_hist[k]) any = 1;
        if (!any) for (int k = 0; k < HIST; k++) { G.y2_hist[k] = (int16_t)lrintf(G.m.y2 * 10000); G.y10_hist[k] = (int16_t)lrintf(G.m.y10 * 10000); }
    }
    if (G.netfs > MAX_ETFS || G.netfs > G.nassets - G.nstocks) G.netfs = 0;
    if (G.nbonds > MAX_BONDS || G.nbonds > G.nassets - G.nstocks - G.netfs) G.nbonds = 0;
    if (!(G.m.hm > 0)) {             /* a save from before yields and streaks */
        G.m.hm = G.m.hc = 1;
        G.m.y2 = G.m.rate + 0.002f; G.m.y10 = G.m.rate + 0.007f; G.m.hy = 0.04f;
    }
    if (G.nbrokers > MAX_BROKERS) G.nbrokers = MAX_BROKERS;
    if (!(G.d[D_OIL].spot > 0)) drv_init();          /* a save from before futures */
    for (int i = 0; i < NUM_DRV; i++) if (!(G.d[i].base > 0)) G.d[i].base = drv_price(i);
    if (G.d_hist_n < 0 || G.d_hist_n > DRV_HIST) G.d_hist_n = 0;
    if (G.d_hist_pos < 0 || G.d_hist_pos >= DRV_HIST) G.d_hist_pos = 0;
    for (int i = 0; i < REV_SLOTS; i++) if (G.rv_cost[i] == 0 && G.rv_pnl[i] == 0) G.rv_open[i] = -1;
    for (int k = 0; k < MAX_TIPS; k++) if (G.tips[k].asset >= G.nassets) G.tips[k].active = 0;
    if (G.hour >= HOURS_PER_DAY) G.hour = 0;
    if (G.day < 0) G.day = 0;
#define RING(n, head, max) do { if ((n) < 0 || (n) > (max)) (n) = 0; if ((head) < 0 || (head) >= (max)) (head) = 0; } while (0)
    RING(G.news_n, G.news_head, MAX_NEWS);
    RING(G.mylog_n, G.mylog_head, MAX_MYLOG);
    RING(G.tape_n, G.tape_head, MAX_TAPE);
    if (G.hist_len != HIST && G.hist_len > 0 && G.hist_len < HIST) {
        /* a smaller ring: put its days in order at the start of ours */
        int L = G.hist_len, p = G.hist_pos, n = G.hist_n;
        if (n < 0 || n > L) n = 0;
        if (p < 0 || p >= L) p = 0;
#define UNWRAP(arr) do { __typeof__((arr)[0]) t_[HIST]; \
            for (int k = 0; k < n; k++) t_[k] = (arr)[(p - n + k + 2 * L) % L]; \
            memset((arr), 0, sizeof(arr)); memcpy((arr), t_, n * sizeof t_[0]); } while (0)
        UNWRAP(G.idx_hist); UNWRAP(G.cidx_hist); UNWRAP(G.eq_hist); UNWRAP(G.y2_hist); UNWRAP(G.y10_hist);
        for (int i = 0; i < MAX_ASSETS; i++) {
            Asset *a = &G.a[i];
            UNWRAP(a->h_c); UNWRAP(a->h_o); UNWRAP(a->h_h); UNWRAP(a->h_l); UNWRAP(a->h_v);
        }
#undef UNWRAP
        G.hist_n = (int16_t)n; G.hist_pos = (int16_t)(n % HIST);
    }
    G.hist_len = HIST;
    RING(G.hist_n, G.hist_pos, HIST);
    if (G.nwatch > MAX_WATCH) G.nwatch = MAX_WATCH;
    for (int i = 0; i < G.nwatch; i++) if (G.watch[i] >= G.nassets) G.watch[i] = 0;
    for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].asset >= G.nassets) G.ord[i].active = 0;
    for (int i = 0; i < MAX_ALERTS; i++) if (G.alerts[i].asset >= G.nassets) G.alerts[i].active = 0;
    for (int i = 0; i < MAX_OPTS; i++) if (G.opt[i].asset >= G.nassets) G.opt[i].active = 0;
    for (int i = 0; i < MAX_NEWS; i++) if (G.news[i].asset >= G.nassets) G.news[i].asset = NO_ASSET;
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        a->tk[sizeof a->tk - 1] = 0; a->name[sizeof a->name - 1] = 0;
        if (a->sector >= NUM_SECTORS) a->sector = 0;
        if (!a->crypto && !(a->shares > 0)) a->shares = 1;
        if (a->crypto && !(a->supply > 0)) a->supply = 1;
        if (!(a->adv > 0)) a->adv = 1;
        if (!a->delisted && !(a->mid > 0)) a->mid = a->price > 0 ? a->price : 1;   /* a bankrupt slot keeps its zeros */
        if (!a->delisted && !(a->prev_close > 0)) a->prev_close = a->mid;
        if (!(a->split_factor > 0)) a->split_factor = 1;
        if (!(a->h > 0)) { a->h = 1; a->unlock_day = a->supply_day = -1; a->hype_left = 60; }
        if (a->h > 9) a->h = 9;
        a->bond = i >= bond0() && i < etf0();
        a->etf = i >= etf0();
        if (is_stock(a) && !(a->etf_ref > 0)) a->etf_ref = a->price;
    }
    if (!G.rng) G.rng = 1;
    if (!(G.start_cash > 0)) G.start_cash = 1;
    G.acc[0].active = 1;
    for (int w = 1; w < MAX_ACCTS; w++) acc_reindex(w);
    for (int i = 0; i < G.nassets; i++) if (G.a[i].h_k < 4 || G.a[i].h_k > 10) bar_scale(&G.a[i]);
}

/* 1 = read through, checksum line found; *match tells whether it agreed */
static int verify(int slot, int *match) {
    if (!r_open(slot)) return 0;
    uint32_t sum = 2166136261u, want = 0;
    int have_fmt = 0, have_sum = 0, n;
    while ((n = r_line(&sum)) >= 0) {
        if (fmt_version(line)) { have_fmt = 1; ver = fmt_version(line); }
        else if (!strncmp(line, "checksum=", 9)) { want = (uint32_t)strtoul(line + 9, NULL, 16); have_sum = 1; }
    }
    r_close();
    if (!have_fmt) return -1;
    *match = have_sum && want == sum;
    return 1;
}

int load_game(int slot) {
    undo_reset();
    if (!plat_fs_ready()) return 0;
    int match = 0, v = verify(slot, &match);
    if (v <= 0) return v;
    if (!r_open(slot)) return 0;
    memset(&G, 0, sizeof G);
    G.hist_len = 200;                    /* saves without the field had a 200-day ring */

    const Sect *S = NULL; uint8_t *base = NULL;
    while (r_line(NULL) >= 0) {
        char *l = line;
        while (*l == ' ' || *l == '\t') l++;
        if (!*l || *l == '#') continue;
        if (*l == '[') {
            char name[16] = {0}; int idx = 0;
            sscanf(l + 1, "%15[a-z] %d", name, &idx);
            S = NULL; base = NULL;
            for (int s = 0; s < NSECTS; s++) if (!strcmp(SECTS[s].name, name)) {
                if (idx >= 0 && idx < SECTS[s].n) { S = &SECTS[s]; base = (uint8_t *)&G + S->base + (uint32_t)idx * S->stride; }
                break;
            }
            continue;
        }
        if (!S) continue;
        char *eq = strchr(l, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = l, *val = eq + 1;
        for (char *e = eq - 1; e >= key && (*e == ' ' || *e == '\t'); e--) *e = 0;
        size_t vl = strlen(val);
        while (vl && (val[vl - 1] == '\r' || val[vl - 1] == ' ')) val[--vl] = 0;
        if (S->f == F_ASSET && load_old_history((Asset *)base, key, val)) continue;
        if (S->f == F_ACCT && load_old_holdings((int)(((Account *)base) - G.acc), key, val)) continue;
        for (const Fld *f = S->f; f->name; f++) if (!strcmp(f->name, key)) { load_field(base, f, val); break; }
    }
    r_close();
    if (ver < 6) {   /* futures' review slots sat right after the old asset table */
        for (int i = NUM_DRV - 1; i >= 0; i--) {
            int o = OLD_MAX_ASSETS + i, n = MAX_ASSETS + i;
            G.rv_open[n] = G.rv_open[o]; G.rv_pnl[n] = G.rv_pnl[o]; G.rv_cost[n] = G.rv_cost[o];
            G.rv_open[o] = 0; G.rv_pnl[o] = G.rv_cost[o] = 0;
        }
    }
    G.magic = GAME_MAGIC; G.version = GAME_VERSION; G.size = sizeof G;
    sanitize();
    bank_setup(0);   /* an older save gets its banks now */
    index_reset();
    G.hdr_eq = equity_of(0);
    return match ? 1 : 2;
}

/* reads just the summary lines at the top of the file */
int slot_info(int slot, int32_t *day, double *eq, uint32_t *seed) {
    if (!plat_fs_ready() || !r_open(slot)) return 0;
    int ok = 0;
    for (int i = 0; i < 12 && r_line(NULL) >= 0; i++) {
        if (fmt_version(line)) ok = 1;
        else if (!strncmp(line, "summary_day=", 12)) *day = (int32_t)strtol(line + 12, NULL, 10);
        else if (!strncmp(line, "summary_equity=", 15)) *eq = strtod(line + 15, NULL);
        else if (!strncmp(line, "summary_seed=", 13)) *seed = (uint32_t)strtoul(line + 13, NULL, 10);
    }
    r_close();
    return ok;
}
