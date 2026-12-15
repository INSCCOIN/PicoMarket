/* Rumours and insider tips.
 *
 * Rumours are public: the market prices in part of the story at once, and
 * days later it is confirmed (the rest of the move) or denied (the early
 * move reverses). About a third come true. Trading on a rumour is legal.
 *
 * Tips are private: a contact tells only you. Most are true. If you trade
 * on a tip that turns out true and profit when the news comes out, that's
 * insider trading: regulators may open a probe, and most probes end in a
 * fine of twice the profit plus legal costs. */
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "game.h"
#include "settings.h"

enum { TK_TAKEOVER, TK_EARN, TK_DRUG, TK_CONTRACT, TK_PROBE, NUM_TK };

static const char *headline(const Tip *t, const char *tk, int stage) {
    static char b[60];
    int up = t->dir > 0;
    switch (stage) {
        case 0:   /* the rumour or tip */
            if (t->insider) {
                switch (t->kind) {
                    case TK_TAKEOVER: snprintf(b, sizeof b, "TIP (only you): %s is about to get a buyout bid", tk); break;
                    case TK_EARN: snprintf(b, sizeof b, "TIP (only you): %s's quarter is far %s than expected", tk, up ? "better" : "worse"); break;
                    case TK_DRUG: snprintf(b, sizeof b, "TIP (only you): %s's drug trial %s", tk, up ? "succeeded" : "failed"); break;
                    case TK_CONTRACT: snprintf(b, sizeof b, "TIP (only you): %s %s its biggest contract", tk, up ? "won" : "lost"); break;
                    default: snprintf(b, sizeof b, "TIP (only you): regulators will raid %s", tk); break;
                }
            } else {
                switch (t->kind) {
                    case TK_TAKEOVER: snprintf(b, sizeof b, "RUMOUR: %s said to be in buyout talks", tk); break;
                    case TK_EARN: snprintf(b, sizeof b, "RUMOUR: %s's quarter said to be %s", tk, up ? "strong" : "weak"); break;
                    case TK_DRUG: snprintf(b, sizeof b, "RUMOUR: %s trial data said to be %s", tk, up ? "positive" : "poor"); break;
                    case TK_CONTRACT: snprintf(b, sizeof b, "RUMOUR: %s said to %s a big contract", tk, up ? "be near" : "be losing"); break;
                    default: snprintf(b, sizeof b, "RUMOUR: probe said to be coming for %s", tk); break;
                }
            }
            break;
        case 1:   /* confirmed */
            switch (t->kind) {
                case TK_EARN: snprintf(b, sizeof b, "%s warns: results %s expectations", tk, up ? "well above" : "far below"); break;
                case TK_DRUG: snprintf(b, sizeof b, "%s trial %s", tk, up ? "succeeds" : "fails"); break;
                case TK_CONTRACT: snprintf(b, sizeof b, "%s %s a major contract", tk, up ? "wins" : "loses"); break;
                default: snprintf(b, sizeof b, "Regulators raid %s offices", tk); break;
            }
            break;
        default:  /* denied */
            snprintf(b, sizeof b, "%s denies the %s story", tk, t->kind == TK_TAKEOVER ? "takeover" : "market");
    }
    return b;
}

static int tip_on(int ai) {
    for (int k = 0; k < MAX_TIPS; k++) if (G.tips[k].active && G.tips[k].asset == ai) return 1;
    return 0;
}

static void new_tip(int insider) {
    int slot = -1;
    for (int k = 0; k < MAX_TIPS; k++) if (!G.tips[k].active) { slot = k; break; }
    if (slot < 0 || !G.nstocks) return;
    int ai = rnd_int(G.nstocks);
    Asset *a = &G.a[ai];
    if (a->delisted || a->halted || tip_on(ai)) return;
    Tip *t = &G.tips[slot];
    memset(t, 0, sizeof *t);
    t->active = 1; t->asset = (uint8_t)ai; t->insider = (uint8_t)insider;
    do t->kind = (uint8_t)rnd_int(NUM_TK);
    while ((t->kind == TK_DRUG && a->sector != SEC_HEALTH) || (t->kind == TK_TAKEOVER && !CFG.f_takeover));
    t->dir = t->kind == TK_TAKEOVER ? 1 : t->kind == TK_PROBE ? -1 : (rnd_f() < 0.5f ? 1 : -1);
    t->size = t->kind == TK_TAKEOVER ? rnd_range(0.2f, 0.45f) : rnd_range(0.06f, 0.16f);
    t->truth = rnd_f() < (insider ? 0.75f : 0.35f);
    t->reveal = (int16_t)(G.day + 2 + rnd_int(7));
    t->pos0 = G.acc[0].pos[ai];
    const char *h = headline(t, a->tk, 0);
    if (insider) {
        add_news(ai, 0, "%s", h);
        snprintf(EV.msg, sizeof EV.msg, "%s", h);
        EV.flags |= EV_PAUSE;
    } else {
        add_news(ai, 0, "%s", h);
        news_gap(ai, t->dir * logf(1 + t->size) * 0.3f, 0);   /* the market half-believes it */
    }
}

static void reveal(Tip *t) {
    Asset *a = &G.a[t->asset];
    int ai = t->asset;
    if (a->delisted) { t->active = 0; return; }
    double pos = G.acc[0].pos[ai];
    float before = a->price;
    float lg = t->dir * logf(1 + t->size);
    if (t->truth) {
        if (t->kind == TK_TAKEOVER) {
            float prem = t->insider ? t->size : t->size * 0.7f;
            force_takeover(ai, prem * 100);
        } else {
            add_news(ai, t->dir, "%s", headline(t, a->tk, 1));
            news_gap(ai, t->insider ? lg : lg * 0.7f, 1);
        }
    } else if (!t->insider) {
        add_news(ai, 0, "%s", headline(t, a->tk, 2));
        news_gap(ai, -lg * 0.3f, 0);
    }
    float after = a->price;
    t->profit = (float)((pos - t->pos0) * (after - before));
    if (t->insider && t->truth && t->profit > 250) {
        float p = 0.35f + fminf(0.5f, t->profit / 50000.0f);
        if (rnd_f() < p) {
            t->stage = 1;
            t->reveal = (int16_t)(G.day + 5 + rnd_int(16));
            G.n_probes++;
            add_news(ai, -1, "Regulators probe suspicious trading in %s before the news", a->tk);
            snprintf(EV.msg, sizeof EV.msg, "Regulators are looking at your %s trades", a->tk);
            EV.flags |= EV_PAUSE;
            return;
        }
    }
    t->active = 0;
}

static void decide(Tip *t) {
    const char *tk = G.a[t->asset].tk;
    if (rnd_f() < 0.75f) {
        double fine = 2.0 * t->profit + 5000;
        G.acc[0].cash -= fine;
        G.fines += fine; G.n_fines++;
        log_player(t->asset, SIDE_SELL, 9, 0, (float)fine, (float)-fine);   /* kind 9: fine */
        char m[24]; fmt_money(m, fine);
        add_news(t->asset, -1, "You are fined %s for insider trading in %s", m, tk);
        snprintf(EV.msg, sizeof EV.msg, "Fined %s for insider trading in %s", m, tk);
    } else {
        add_news(t->asset, 1, "The probe into your %s trades ends: no charges", tk);
        snprintf(EV.msg, sizeof EV.msg, "Probe into your %s trades dropped", tk);
    }
    EV.flags |= EV_PAUSE;
    t->active = 0;
}

void tips_day(void) {
    for (int k = 0; k < MAX_TIPS; k++) {
        Tip *t = &G.tips[k];
        if (!t->active || G.day < t->reveal) continue;
        if (t->stage == 0) reveal(t); else decide(t);
    }
    if (!CFG.f_tips || !CFG.f_news || G.frozen) return;
    float r = rnd_f();
    if (r < 0.04f) new_tip(0);
    else if (r < 0.065f) new_tip(1);
}
