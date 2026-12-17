#include <ctype.h>
#include <dirent.h>
/* Desktop harness: runs the exact game code headless for tests, benchmarks
 * and scripted screenshots.
 *   picomarket_host --selftest
 *   picomarket_host --bench DAYS [--seed N]
 *   picomarket_host --script FILE      (see tools/shots.txt; also: theme N)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "../../src/ui.h"
#include "../../src/settings.h"

static uint32_t vclock = 1000;
static uint8_t rgb[SCR_MAX_H][SCR_MAX_W][3];
static int keyq[256], kh, kt;

uint32_t plat_ms(void) { return vclock; }
int plat_key(void) { if (kh == kt) return -1; int k = keyq[kh]; kh = (kh + 1) & 255; return k; }
static void push_key(int k) { keyq[kt] = k; kt = (kt + 1) & 255; }
static int mq[16][3], mh, mt;
int plat_mouse(int *x, int *y) { if (mh == mt) return -1; int *e = mq[mh]; mh = (mh + 1) & 15; *x = e[1]; *y = e[2]; return e[0]; }
static void push_mouse(int m, int x, int y) { mq[mt][0] = m; mq[mt][1] = x; mq[mt][2] = y; mt = (mt + 1) & 15; }
void plat_lcd_row(int y, const uint8_t *row4) {
    for (int x = 0; x < SCR_W; x++) {
        int c = (x & 1) ? (row4[x >> 1] & 15) : (row4[x >> 1] >> 4);
        uint32_t p = PALETTE[c];
        rgb[y][x][0] = p >> 16; rgb[y][x][1] = p >> 8; rgb[y][x][2] = p;
    }
}
void plat_lcd_done(void) {}
int plat_battery(void) { return -1; }
static int host_mhz = 150;
int plat_set_cpu_mhz(int mhz) { host_mhz = mhz < 100 ? 100 : mhz > 300 ? 300 : mhz; return host_mhz; }
int plat_cpu_mhz(void) { return host_mhz; }
void plat_idle(void) {}

/* the SD card is a folder: <sd_root>/PicoMarket/... ; --nosd removes it */
static const char *sd_root = "sdcard";
static int no_sd;
int tones;
static void sd_path(char *b, const char *name) { snprintf(b, 512, "%s/PicoMarket/%s", sd_root, name); }
int plat_fs_ready(void) {
    if (no_sd) return 0;
    char cmd[600]; snprintf(cmd, sizeof cmd, "mkdir -p %s/PicoMarket/Challenges", sd_root);
    return system(cmd) == 0;
}
void plat_fs_rescan(void) {}
int plat_fs_info(char *buf, int len) {
    if (no_sd) { snprintf(buf, len, "No SD card"); return 0; }
    snprintf(buf, len, "Desktop folder %s/PicoMarket", sd_root); return 1;
}
void *plat_fopen(const char *name, int write) {
    if (!plat_fs_ready()) return NULL;
    char p[512]; sd_path(p, name);
    return fopen(p, write == 2 ? "ab" : write ? "wb" : "rb");
}
int plat_fwrite(void *f, const void *d, int n) { return (int)fwrite(d, 1, (size_t)n, f); }
int plat_fread(void *f, void *d, int n) { return (int)fread(d, 1, (size_t)n, f); }
int plat_fclose(void *f) { return fclose(f) == 0; }
int plat_fremove(const char *name) { if (no_sd) return 0; char p[512]; sd_path(p, name); return remove(p) == 0; }
int plat_dir(const char *sub, int (*cb)(const char *name, void *ctx), void *ctx) {
    if (!plat_fs_ready()) return 0;
    char p[512]; sd_path(p, sub);
    DIR *d = opendir(p);
    if (!d) return 0;
    struct dirent *e; int n = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        n++;
        if (cb && !cb(e->d_name, ctx)) break;
    }
    closedir(d);
    return n;
}
void plat_tone(int hz, int ms, int vol) { (void)hz; (void)ms; (void)vol; tones++; }
void plat_palette_changed(void) {}

static void shot(const char *fn) {
    gfx_flush(1);
    FILE *f = fopen(fn, "wb");
    if (!f) { perror(fn); return; }
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (int y = 0; y < SCR_H; y++) fwrite(rgb[y], 3, SCR_W, f);
    fclose(f);
}

static int keyname(const char *s) {
    static const struct { const char *n; int k; } T[] = {
        {"up",K_UP},{"down",K_DOWN},{"left",K_LEFT},{"right",K_RIGHT},{"enter",K_ENTER},{"esc",K_ESC},
        {"bs",K_BS},{"tab",K_TAB},{"del",K_DEL},{"pgup",K_PGUP},{"pgdn",K_PGDN},{"space",' '},
        {"f1",K_F1},{"f2",K_F2},{"f3",K_F3},{"f4",K_F4},{"f5",K_F5},{"f6",K_F6},{"f7",K_F7},{"f8",K_F8},{"f9",K_F9},{"f10",K_F10},{"home",K_HOME},{"end",K_END} };
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (!strcmp(s, T[i].n)) return T[i].k;
    return (unsigned char)s[0];
}

static void run_frames(int ms) {
    for (int t = 0; t < ms; t += 16) { vclock += 16; ui_frame(); }
}

static int run_script(const char *fn) {
    FILE *f = fopen(fn, "r");
    if (!f) { perror(fn); return 1; }
    char line[256];
    ui_init();
    ui_frame();
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        char *arg = strchr(line, ' ');
        if (arg) *arg++ = 0; else arg = "";
        if (!strcmp(line, "key")) { for (char *t = strtok(arg, " "); t; t = strtok(NULL, " ")) { push_key(keyname(t)); ui_frame(); } }
        else if (!strcmp(line, "text")) {
            /* @TK stands for a random ticker of the current world */
            char buf[256] = ""; static unsigned r = 1;
            for (char *c = arg; *c; c++) {
                if (!strncmp(c, "@TK", 3) && G.nassets) { r = r * 1103515245u + 12345u; strcat(buf, G.a[(r >> 8) % G.nassets].tk); c += 2; }
                else { size_t n = strlen(buf); if (n < 250) { buf[n] = *c; buf[n + 1] = 0; } }
            }
            for (char *c = buf; *c; c++) { push_key((unsigned char)*c); ui_frame(); }
        }
        else if (!strcmp(line, "wait")) run_frames(atoi(arg));
        else if (!strcmp(line, "ticks")) { int n = atoi(arg); for (int i = 0; i < n; i++) sim_tick(); EV.flags = 0; U.dirty = 1; ui_frame(); }
        else if (!strcmp(line, "shot")) { ui_frame(); shot(arg); printf("wrote %s\n", arg); }
        else if (!strcmp(line, "world")) {   /* world SEED STOCKS COINS FUNDS: start a game of that size */
            NewGameOpts o = { 1, 100000, 24, 10, 24 };
            sscanf(arg, "%u %d %d %d", &o.seed, &o.nstocks, &o.ncoins, &o.nbrokers);
            world_new(&o); U.screen = SCR_MARKET; U.dirty = 1; ui_frame();
        }
        else if (!strcmp(line, "save")) printf("save %d: %d\n", atoi(arg), save_game(atoi(arg)));
        else if (!strcmp(line, "load")) { printf("load %d: %d\n", atoi(arg), load_game(atoi(arg))); U.have_game = 1; U.screen = SCR_MARKET; U.dirty = 1; ui_frame(); }
        else if (!strcmp(line, "move") || !strcmp(line, "drag")) {
            /* move X Y (frame pixels): hover; drag X0 Y0 X1 Y1: press, move, release */
            int a = 0, b = 0, c = 0, d = 0; sscanf(arg, "%d %d %d %d", &a, &b, &c, &d);
            if (line[0] == 'm') push_mouse(M_MOVE, a, b);
            else { push_mouse(M_MOVE, a, b); push_mouse(M_LEFT, a, b); push_mouse(M_MOVE, (a + c) / 2, d); push_mouse(M_MOVE, c, d); push_mouse(M_LEFT_UP, c, d); }
            for (int i = 0; i < 30; i++) { vclock += 5; ui_frame(); }
        }
        else if (!strcmp(line, "click") || !strcmp(line, "rclick") || !strcmp(line, "wheel")) {
            /* click COL ROW (a text cell), rclick, wheel up|down; then frames for the selection to walk */
            int c = 0, r = 0; sscanf(arg, "%d %d", &c, &r);
            int m = line[0] == 'c' ? M_LEFT : line[0] == 'r' ? M_RIGHT : strstr(arg, "up") ? M_WHEEL_UP : M_WHEEL_DOWN;
            push_mouse(m, c * CW + 2, ROWY(r) + CH / 2);
            for (int i = 0; i < 300; i++) { vclock += 5; ui_frame(); }
        }
        else if (!strcmp(line, "screen")) { U.screen = atoi(arg); U.t_on = U.cmd_on = 0; U.dirty = 1; ui_frame(); }
        else if (!strcmp(line, "size")) { int w = 320, h = 320; sscanf(arg, "%d %d", &w, &h); gfx_set_size(w, h); U.dirty = 1; ui_frame(); }
        else if (!strcmp(line, "theme")) { CFG.theme = atoi(arg); settings_apply(); U.dirty = 1; ui_frame(); }
        else if (!strcmp(line, "print")) printf("stocks %d coins %d day %d hour %d eq %.2f cash %.2f screen %d opts %d mhz %d msg '%s'\n", G.nstocks, n_coins(), G.day, G.hour, equity_of(0), G.acc[0].cash, U.screen, opt_count(), plat_cpu_mhz(), U.msg);
    }
    fclose(f);
    return 0;
}

/* ---------------- self tests ---------------- */
static int fails;
#define CHECK(c, ...) do { if (c) { printf("  ok   "); } else { printf("  FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

/* units in existence, in pre-split terms */
static double total_units(int ai) {
    double s = G.a[ai].mm_inv + G.a[ai].retail_pos;
    for (int w = 0; w <= G.nbrokers; w++) s += pos_of(w, ai);
    return s / (G.a[ai].split_factor > 0 ? G.a[ai].split_factor : 1);
}

static uint32_t state_hash(void) {
    uint32_t h = 2166136261u;
    G.hdr_eq = 0;
    const uint8_t *p = (const uint8_t *)&G;
    for (size_t i = 0; i < sizeof G; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

static int files_equal(const char *a, const char *b) {
    char pa[512], pb[512]; sd_path(pa, a); sd_path(pb, b);
    FILE *fa = fopen(pa, "rb"), *fb = fopen(pb, "rb");
    int same = fa && fb;
    while (same) { int ca = fgetc(fa), cb = fgetc(fb); if (ca != cb) same = 0; if (ca == EOF) break; }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
}

/* change the first line starting with `key` to `repl`+rest */
static void edit_file(const char *name, const char *key, const char *repl) {
    char p[512]; sd_path(p, name);
    FILE *f = fopen(p, "rb"); if (!f) return;
    static char buf[1 << 21]; size_t n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0;
    char *at = strstr(buf, key); if (!at) return;
    f = fopen(p, "wb");
    fwrite(buf, 1, (size_t)(at - buf), f); fputs(repl, f); fputs(at + strlen(key), f);
    fclose(f);
}

static void sim_tick_day(void) { for (int h = 0; h < HOURS_PER_DAY; h++) sim_tick(); }

static void new_world(uint32_t seed, int nb) {
    NewGameOpts o = { seed, 100000, 24, 10, nb };
    world_new(&o);
}

int stats_main(int days);
static int order_peak(void) {
    settings_defaults(); settings_apply();
    int peak = 0;
    for (int seed = 1; seed <= 3; seed++) {
        new_world(seed, 64);
        for (int k = 0; k < 300 * HOURS_PER_DAY; k++) {
            sim_tick();
            int n = 0; for (int i = 0; i < MAX_ORDERS; i++) n += G.ord[i].active;
            if (n > peak) peak = n;
        }
    }
    printf("peak active orders %d of %d\n", peak, MAX_ORDERS);
    return 0;
}

static int selftest(void) {
    printf("PicoMarket self-test, Game struct = %zu bytes\n", sizeof(Game));
    settings_defaults(); settings_apply();    /* whatever settings.config says */
    new_world(42, 24);
    printf("world: %d assets (%d stocks), %d brokers\n", G.nassets, G.nstocks, G.nbrokers);
    for (int i = 0; i < G.nassets; i++) {
        Asset *a = &G.a[i];
        if (i < 4 || i == G.nstocks || i == G.nstocks + 3)
            printf("   %-5s %-21s %-10s px %10.4f fair %10.4f vol %.2f\n", a->tk, a->name, sector_name(a->sector), a->price, a->fair, a->vol);
    }

    int ai = 0; Asset *a = &G.a[ai];
    char err[64]; float avg;
    double u0 = total_units(ai);
    Order o = {0}; o.owner = 0; o.asset = ai; o.side = SIDE_BUY; o.type = OT_MARKET; o.qty = 100;
    CHECK(place_order(&o, err, 64) && G.ppos[ai] == 100, "market buy fills: %s", err);
    o.side = SIDE_SELL; o.qty = 500;
    place_order(&o, err, 64);
    CHECK(G.ppos[ai] == 0, "sell more than held is clipped to the position (%s)", err);
    o.qty = 10;
    CHECK(!place_order(&o, err, 64), "selling shares not held is rejected: %s", err);
    o.side = SIDE_BUY; o.qty = 1e9f;
    CHECK(!place_order(&o, err, 64), "oversized buy rejected: %s", err);
    CHECK(fabs(total_units(ai) - u0) < 1e-3, "units conserved after trades");

    /* walking the book */
    float t0 = ask_of(a);
    float q = a->adv * 0.05f;
    estimate_fill(ai, SIDE_BUY, q, &avg);
    CHECK(avg > t0, "big order estimate walks the book: touch %.3f avg %.3f", t0, avg);

    /* limit order rests, then fills when price comes */
    G.acc[0].cash = 1e7;
    Order l = {0}; l.owner = 0; l.asset = ai; l.side = SIDE_BUY; l.type = OT_LIMIT; l.qty = 50; l.gtc = 1;
    l.price = bid_of(a) * 0.97f;
    uint32_t id = place_order(&l, err, 64);
    CHECK(id > 1 && find_order(id), "limit below market rests: %s", err);
    a->mid *= 0.95f; a->price = a->mid;
    process_orders();
    CHECK(!find_order(id) && G.ppos[ai] == 50, "limit fills when the ask trades through (pos %.0f)", G.ppos[ai]);

    /* stop fires */
    Order s = {0}; s.owner = 0; s.asset = ai; s.side = SIDE_SELL; s.type = OT_STOP; s.qty = 50; s.gtc = 1;
    s.stop = a->price * 0.97f;
    id = place_order(&s, err, 64);
    EV.flags = 0;
    a->mid *= 0.95f; a->price = a->mid;
    process_orders();
    CHECK(G.ppos[ai] == 0 && (EV.flags & EV_PAUSE), "stop fires and asks the UI to pause: %s", EV.msg);
    EV.flags = 0;

    /* trailing stop follows price up */
    o.side = SIDE_BUY; o.type = OT_MARKET; o.qty = 40; place_order(&o, err, 64);
    Order tr = {0}; tr.owner = 0; tr.asset = ai; tr.side = SIDE_SELL; tr.type = OT_TRAIL; tr.qty = 40; tr.trail = 0.05f; tr.gtc = 1;
    id = place_order(&tr, err, 64);
    float start = a->price;
    a->mid = a->price = start * 1.10f; process_orders();
    Order *to = find_order(id);
    CHECK(to && to->ref >= start * 1.099f, "trailing stop ratchets up (ref %.3f)", to ? to->ref : 0);
    a->mid = a->price = start * 1.10f * 0.94f; process_orders();
    CHECK(!find_order(id) && G.ppos[ai] == 0, "trailing stop fires on the way down");
    EV.flags = 0;

    /* bracket */
    Order br = {0}; br.owner = 0; br.asset = ai; br.side = SIDE_BUY; br.type = OT_MARKET; br.qty = 30;
    br.sl = a->price * 0.9f; br.tp = a->price * 1.1f;
    place_order(&br, err, 64);
    int legs = 0; for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].owner == 0 && G.ord[i].oco) legs++;
    CHECK(legs == 2, "bracket places linked stop-loss and take-profit (%d legs)", legs);
    a->mid = a->price = a->price * 1.15f; process_orders();
    legs = 0; for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].owner == 0) legs++;
    CHECK(G.ppos[ai] == 0 && legs == 0, "take-profit fills and cancels the stop-loss");

    /* short + margin call */
    G.acc[0].cash = 20000;
    float px = a->price;
    Order sh = {0}; sh.owner = 0; sh.asset = ai; sh.side = SIDE_SHORT; sh.type = OT_MARKET; sh.qty = lot_round(a, 30000 / px);
    place_order(&sh, err, 64);
    CHECK(G.ppos[ai] < 0, "short opens: %s", err);
    a->mid = a->price = px * 1.6f;
    EV.flags = 0;
    margin_check(0);
    CHECK(G.ppos[ai] == 0 || equity_of(0) >= 0.3 * short_value(0), "margin call buys in the short: %s", EV.msg);
    EV.flags = 0;

    /* TWAP */
    G.acc[0].cash = 1e7;
    Order tw = {0}; tw.owner = 0; tw.asset = ai; tw.side = SIDE_BUY; tw.type = OT_TWAP; tw.qty = 700; tw.twap_n = 7;
    id = place_order(&tw, err, 64);
    for (int i = 0; i < 7; i++) process_orders();
    CHECK(!find_order(id) && fabs(G.ppos[ai] - 700) < 1, "TWAP works the order over 7 slices (pos %.0f)", G.ppos[ai]);

    /* crypto fractional */
    int ci = G.nstocks + 3;
    Order cb = {0}; cb.owner = 0; cb.asset = ci; cb.side = SIDE_BUY; cb.type = OT_MARKET; cb.qty = 0.5f;
    if (G.a[ci].price > 1000) { place_order(&cb, err, 64); CHECK(G.ppos[ci] > 0.49f, "fractional crypto buy: %s", err); }
    else { cb.qty = 1000.25f; place_order(&cb, err, 64); CHECK(G.ppos[ci] > 0, "crypto buy: %s", err); }

    /* long simulation: stability, conservation, volatility */
    new_world(7, getenv("NB") ? atoi(getenv("NB")) : 24);
    double before[MAX_ASSETS];
    for (int i = 0; i < G.nassets; i++) before[i] = total_units(i);
    clock_t c0 = clock();
    int days = 500;
    for (int d = 0; d < days * HOURS_PER_DAY; d++) sim_tick();
    double secs = (double)(clock() - c0) / CLOCKS_PER_SEC;
    int conserved = 1, finite = 1;
    for (int i = 0; i < G.nassets; i++) {
        if (fabs(total_units(i) - before[i]) > fabs(before[i]) * 1e-4 + 1) conserved = 0;
        if (!G.a[i].delisted && (!isfinite(G.a[i].price) || G.a[i].price <= 0)) { finite = 0; printf("   bad %s %g fair %g\n", G.a[i].tk, G.a[i].price, G.a[i].fair); }
    }
    CHECK(conserved, "units conserved across all accounts after %d days", days);
    CHECK(finite, "all prices positive and finite");
    printf("  %d days in %.2fs host (%.3f ms/hour tick)\n", days, secs, secs * 1000 / (days * HOURS_PER_DAY));
    printf("  ticker   price      fair    vol(target)  realized\n");
    int n = G.hist_n - 1; int bad = 0;
    for (int i = 0; i < G.nassets; i++) {
        Asset *x = &G.a[i];
        double s = 0, s2 = 0; int m = 0;
        for (int k = 1; k < n; k++) {
            float c1 = bar_close(x, (G.hist_pos - n + k - 1 + HIST * 2) % HIST);
            float c2 = bar_close(x, (G.hist_pos - n + k + HIST * 2) % HIST);
            double r = log(c2 / c1); s += r; s2 += r * r; m++;
        }
        double sd = sqrt(s2 / m - (s / m) * (s / m)) * sqrt(DAYS_PER_YEAR);
        if (!x->stable && !x->delisted && (sd > x->vol * 2.2 || sd < x->vol * 0.4)) { bad++; printf("   outlier %-5s vol %.3f realized %.3f\n", x->tk, x->vol, sd); }
        if (i % 4 == 0) printf("  %-5s %10.4f %10.4f   %5.2f      %5.2f\n", x->tk, x->price, x->fair, x->vol, sd);
    }
    CHECK(bad <= G.nassets / 6, "realized volatility near targets (%d outliers)", bad);
    {   /* bonds, the yield curve and coin events over a long run */
        new_world(11, 16);
        int g10 = bond0() + 1, inv = 0, unl = 0;
        float lo = 1e9f, hi = 0, s0 = 0;
        for (int i = G.nstocks; i < G.nstocks + n_coins(); i++) s0 += G.a[i].supply;
        for (int d = 0; d < 1500; d++) {
            for (int h = 0; h < HOURS_PER_DAY; h++) sim_tick();
            float px = G.a[g10].price; if (px < lo) lo = px; if (px > hi) hi = px;
            if (G.m.inverted) inv++;
        }
        float s1 = 0; for (int i = G.nstocks; i < G.nstocks + n_coins(); i++) s1 += G.a[i].supply;
        unl = s1 != s0;
        CHECK(G.nbonds == MAX_BONDS && G.a[g10].bond && !strcmp(G.a[g10].tk, "GOV10"), "%d bond funds listed", G.nbonds);
        CHECK(lo > 60 && hi < 140 && hi > lo * 1.03f, "10-year bond moves with yields (%.1f..%.1f)", lo, hi);
        CHECK(inv > 0 && inv < 1200, "yield curve inverts sometimes (%d of 1500 days)", inv);
        CHECK(unl, "coin supply changes from unlocks, halvings and burns");
        char e[64]; CHECK(!opt_buy(g10, 1, 100, 30, 1, e, sizeof e), "options refuse bonds");
    }
    {   /* index funds follow their holdings and pass on dividends */
        new_world(12, 8);
        int mk = etf0();
        CHECK(G.netfs >= 2 && G.a[mk].etf && !strcmp(G.a[mk].tk, "MKT"), "%d index funds listed", G.netfs);
        G.ppos[mk] = 100; G.acc[0].cash -= 100 * G.a[mk].price;
        double i0 = 1000.0 * index_value(0) / G.idx_base, p0 = G.a[mk].price, c0 = G.acc[0].cash;
        for (int d = 0; d < 40 * HOURS_PER_DAY; d++) sim_tick();
        double ir = 1000.0 * index_value(0) / G.idx_base / i0, er = G.a[mk].price / p0;
        CHECK(fabs(er / ir - 1) < 0.08, "MKT tracks the market (%.3f vs index %.3f)", er, ir);
        CHECK(G.acc[0].cash > c0, "MKT paid dividends (%.2f)", G.acc[0].cash - c0);
        int sx = etf0() + 1, sec = G.a[sx].etf_sec, ok = sec < NUM_STOCK_SECTORS;
        for (int i = 0; i < G.nstocks; i++) if (etf_holds(&G.a[sx], &G.a[i]) && G.a[i].sector != sec) ok = 0;
        CHECK(ok, "%s holds only %s stocks", G.a[sx].tk, sector_name(sec));
    }
    printf("  stock index %.1f, crypto index %.1f, phase %s, rate %.2f%%\n",
           G.idx_hist[(G.hist_pos - 1 + HIST) % HIST], G.cidx_hist[(G.hist_pos - 1 + HIST) % HIST], phase_name(G.m.phase), G.m.rate * 100);
    int active = 0; for (int w = 1; w <= G.nbrokers; w++) if (G.acc[w].trades) active++;
    CHECK(active >= G.nbrokers * 2 / 3, "%d/%d brokers trading", active, G.nbrokers);

    /* save / load round trip: load, save again, files must match byte for byte */
    static Game g_saved; g_saved = G;
    int32_t day = G.day;
    CHECK(save_game(3) > 0, "save to %s", slot_file(3));
    uint32_t h0 = state_hash();
    sim_tick();
    int lr = load_game(3);
    CHECK(lr == 1 && G.day == day, "load restores the game (result %d)", lr);
    if (getenv("DBGSAVE")) { static Game g2; G = g_saved; g2 = G; G.hdr_eq = 0; g2.hdr_eq = 0; load_game(3); G.hdr_eq = 0;
        for (size_t o = 0; o < sizeof G; o++) if (((uint8_t*)&G)[o] != ((uint8_t*)&g2)[o]) {
            size_t ao = o - offsetof(Game, a); printf("diff at %zu (asset %zu off %zu) mid %.9g vs %.9g price %.9g tk %s\n", o, ao / sizeof(Asset), ao % sizeof(Asset), G.a[ao/sizeof(Asset)].mid, g2.a[ao/sizeof(Asset)].mid, g2.a[ao/sizeof(Asset)].price, g2.a[ao/sizeof(Asset)].tk); break; } }
    CHECK(state_hash() == h0, "loaded state equals the saved state exactly");
    save_game(4);
    CHECK(files_equal("save3.txt", "save4.txt"), "re-saving gives an identical text file");
    for (int i = 0; i < 70; i++) sim_tick();
    uint32_t ha = state_hash();
    load_game(3); for (int i = 0; i < 70; i++) sim_tick();
    CHECK(state_hash() == ha, "a loaded game continues exactly as the original");
    int32_t sd_ = 0; double se = 0; uint32_t ss = 0;
    load_game(3);
    CHECK(slot_info(3, &sd_, &se, &ss) && sd_ == G.day && ss == G.seed, "slot summary reads day %d seed %u", sd_ + 1, ss);
    /* hand-edited save: still loads, flagged */
    edit_file("save3.txt", "cash=", "cash=9");
    CHECK(load_game(3) == 2, "an edited save loads but is flagged as edited");
    CHECK(load_game(7) == 0, "missing slot reports empty");
    delete_save(4);
    CHECK(!slot_info(4, &sd_, &se, &ss), "deleted save is gone");

    /* options */
    new_world(5, 8);
    G.acc[0].cash = 1e6;
    int oi = 0; while (G.a[oi].crypto) oi++;
    Asset *oa = &G.a[oi];
    int ex = opt_expiry(0);
    float k = opt_strike(oi, 0);
    float c = opt_theo(oi, 1, k, ex), p = opt_theo(oi, 0, k, ex);
    float t_ = ((float)(ex - G.day) + 1) / DAYS_PER_YEAR;
    float parity = oa->mid - k * expf(-G.m.rate * t_);
    CHECK(fabsf((c - p) - parity) < 0.02f * oa->mid, "put-call parity holds (C-P %.3f vs %.3f)", c - p, parity);
    CHECK(opt_ask(oi, 1, k, ex) > opt_bid(oi, 1, k, ex), "option ask above bid");
    double eq0 = equity_of(0);
    CHECK(opt_buy(oi, 1, k, ex, 3, err, 64), "buy 3 calls: %s", err);
    CHECK(opt_count() == 1 && equity_of(0) < eq0 && equity_of(0) > eq0 * 0.99, "call position held, spread cost only (%.0f -> %.0f)", eq0, equity_of(0));
    CHECK(!opt_buy(G.nstocks + 1, 1, 1, ex, 1, err, 64), "crypto options refused: %s", err);
    oa->mid = oa->price = k * 1.3f;
    double cash0 = G.acc[0].cash;
    while (G.day <= ex) sim_tick();
    CHECK(opt_count() == 0 && G.acc[0].cash > cash0, "calls settle in cash at expiry (+%.0f)", G.acc[0].cash - cash0);
    int ex2 = opt_expiry(1);
    opt_buy(oi, 0, opt_strike(oi, 0), ex2, 2, err, 64);
    double c1 = G.acc[0].cash;
    CHECK(opt_sell(0, 2, err, 64) || opt_sell(1, 2, err, 64), "puts sold back before expiry");
    CHECK(G.acc[0].cash > c1 && opt_count() == 0, "sale credits cash");

    /* bankruptcy and IPO */
    new_world(11, 12);
    int bi = 2;
    G.acc[0].cash = 1e6;
    Order bo = {0}; bo.owner = 0; bo.asset = bi; bo.side = SIDE_BUY; bo.type = OT_MARKET; bo.qty = 100;
    place_order(&bo, err, 64);
    char oldtk[8]; strcpy(oldtk, G.a[bi].tk);
    double before_bk = equity_of(0);
    int nb_before = G.n_bankrupt;
    force_bankrupt(bi);
    CHECK(G.a[bi].delisted && G.ppos[bi] == 0 && G.n_bankrupt == nb_before + 1, "bankruptcy delists %s and wipes holders", oldtk);
    CHECK(equity_of(0) < before_bk, "the position is lost");
    CHECK(find_asset(oldtk) < 0, "dead ticker no longer found");
    Order bo2 = bo; bo2.qty = 10;
    CHECK(!place_order(&bo2, err, 64), "orders on a delisted stock are refused: %s", err);
    int guard = 0;
    while (G.a[bi].delisted && guard++ < 60 * HOURS_PER_DAY) sim_tick();
    CHECK(!G.a[bi].delisted && G.n_ipo == 1, "a new company IPOs in the slot: %s %s", G.a[bi].tk, G.a[bi].name);
    for (int i = 0; i < 10 * HOURS_PER_DAY; i++) sim_tick();
    CHECK(isfinite(G.a[bi].price) && G.a[bi].price > 0, "the IPO trades (%s @ %.2f)", G.a[bi].tk, G.a[bi].price);
    /* natural rate over a long run */
    new_world(3, 24);
    for (int i = 0; i < 1500 * HOURS_PER_DAY; i++) sim_tick();
    printf("  1500 days: %d bankruptcies, %d IPOs\n", G.n_bankrupt, G.n_ipo);
    CHECK(G.n_ipo >= 1 && G.n_ipo <= 30, "corporate events happen at a sane rate");
    int okp = 1; for (int i = 0; i < G.nassets; i++) if (!G.a[i].delisted && !(G.a[i].price > 0 && isfinite(G.a[i].price))) okp = 0;
    CHECK(okp, "prices stay finite through bankruptcies and IPOs");

    /* splits keep prices in range and conserve value */
    new_world(21, 8);
    G.acc[0].cash = 1e7;
    int si = 1;
    Order so = {0}; so.owner = 0; so.asset = si; so.side = SIDE_BUY; so.type = OT_MARKET; so.qty = 200;
    place_order(&so, err, 64);
    double eq_s = equity_of(0), pos_s = G.ppos[si];
    G.a[si].mid = G.a[si].price = 2400;
    double eq_hi = equity_of(0);
    split_check();
    CHECK(G.a[si].price <= MAX_STOCK_PRICE && fabs(G.ppos[si] - pos_s * 10) < 1e-6, "stock above %.0f splits 10-for-1 (%.2f, %.0f shares)", MAX_STOCK_PRICE, G.a[si].price, G.ppos[si]);
    CHECK(fabs(equity_of(0) - eq_hi) < 1, "split keeps your equity (%.0f vs %.0f)", equity_of(0), eq_hi);
    (void)eq_s;
    int okr = 1;
    for (int d = 0; d < 400 * HOURS_PER_DAY; d++) sim_tick();
    for (int i = 0; i < G.nassets; i++) {
        Asset *x = &G.a[i];
        if (x->delisted || x->stable) continue;
        if (!x->crypto && x->price > MAX_STOCK_PRICE * 1.5f) okr = 0;
        if (x->crypto && (x->price > MAX_COIN_PRICE * 1.5f || x->price < MIN_COIN_PRICE * 0.5f)) okr = 0;
    }
    CHECK(okr, "after 400 days every price is inside the limits");

    /* the biggest world */
    NewGameOpts big = { 77, 100000, MAX_STOCKS, MAX_COINS, MAX_BROKERS };
    world_new(&big);
    CHECK(G.nstocks == MAX_STOCKS && G.nassets == MAX_ASSETS && G.nbrokers == MAX_BROKERS, "max world: %d stocks, %d coins, %d brokers", G.nstocks, n_coins(), G.nbrokers);
    int dup = 0;
    for (int i = 0; i < G.nassets; i++) for (int j = i + 1; j < G.nassets; j++) if (!strcmp(G.a[i].tk, G.a[j].tk)) dup++;
    CHECK(!dup, "all %d tickers unique", G.nassets);
    clock_t cbk = clock();
    for (int d = 0; d < 200 * HOURS_PER_DAY; d++) sim_tick();
    double bs = (double)(clock() - cbk) / CLOCKS_PER_SEC;
    printf("  max world: %.3f ms per hour tick on this host\n", bs * 1000 / (200 * HOURS_PER_DAY));
    int fin = 1; for (int i = 0; i < G.nassets; i++) if (!G.a[i].delisted && !(G.a[i].price > 0 && isfinite(G.a[i].price))) fin = 0;
    CHECK(fin, "max world runs 200 days with finite prices");
    CHECK(save_game(5) > 0 && load_game(5) == 1 && G.nassets == MAX_ASSETS, "max world saves and loads");
    delete_save(5);

    /* worlds with no stocks, or no coins */
    {
        int sizes[3][2] = { { 0, 10 }, { 0, 0 }, { 12, 0 } };
        for (int z = 0; z < 3; z++) {
            NewGameOpts zo = { 31 + z, 100000, sizes[z][0], sizes[z][1], 12 };
            world_new(&zo);
            for (int d = 0; d < 300 * HOURS_PER_DAY; d++) sim_tick();
            int ok = G.nassets > 0, nonstable = 0;
            for (int i = 0; i < G.nassets; i++) {
                if (!(G.a[i].price > 0 && isfinite(G.a[i].price)) && !G.a[i].delisted) ok = 0;
                if (!G.a[i].stable) nonstable++;
            }
            ok = ok && nonstable > 0 && isfinite(equity_of(0));
            CHECK(ok && save_game(7) > 0 && load_game(7) == 1, "%d stocks, %d coins asked: %d stocks, %d coins, 300 days, saves and loads",
                  sizes[z][0], sizes[z][1], G.nstocks, n_coins());
        }
        delete_save(7);
    }

    /* determinism */
    new_world(99, 16); for (int i = 0; i < 700; i++) sim_tick(); uint32_t h1 = state_hash();
    new_world(99, 16); for (int i = 0; i < 700; i++) sim_tick(); uint32_t h2 = state_hash();
    CHECK(h1 == h2, "same seed gives the same world and history");

    /* settings file round trip */
    settings_defaults(); CFG.theme = TH_AMBER; CFG.currency = 1; CFG.autosave = 2; CFG.tabs_bottom = 1; CFG.volume = 7;
    CHECK(settings_save(), "settings.config written");
    settings_defaults();
    CHECK(settings_load() && CFG.theme == TH_AMBER && CFG.currency == 1 && CFG.autosave == 2 && CFG.tabs_bottom && CFG.volume == 7,
          "settings.config read back");
    /* every key of the new settings survives the file */
    settings_defaults(); CFG.f_crypto = 0; CFG.fees = FEE_FLAT; CFG.volatility = VOL_CHAOTIC; CFG.theme = TH_FOREST;
    CFG.accent = 4; CFG.short_nums = 1; CFG.price_dec = 3; CFG.date_fmt = DATE_HIDDEN; CFG.hdr_cash = 1; CFG.s_year = 1;
    CFG.key_repeat = 3; CFG.csv_on = 1; CFG.csv_every = CSV_MONTH; CFG.start_cash = 5; CFG.f_splits = 0; CFG.drip = 3; CFG.chart_pal = 2; CFG.explain = 0; CFG.f_etfs = 0; CFG.cpu_speed = 5; CFG.cpu_dynamic = 1;
    Settings want = CFG;
    settings_save(); settings_defaults(); settings_load();
    CHECK(!memcmp(&want, &CFG, sizeof CFG), "all %d settings read back exactly", (int)(sizeof CFG / sizeof(int)));
    /* custom starting cash */
    settings_defaults(); CFG.start_cash = CASH_CUSTOM; CFG.custom_cash = 1234567;
    settings_save(); settings_defaults(); settings_load(); settings_apply();
    CHECK(CFG.start_cash == CASH_CUSTOM && start_cash_value(CFG.start_cash) == 1234567, "custom starting cash read back");
    CHECK(cash_step(1234567, 1) == 2000000 && cash_step(1234567, -1) == 1000000 && cash_step(100, -1) == 100 &&
          cash_step(1000000000, 1) == 1000000000 && cash_step(5000, 1) == 10000, "custom cash steps 1-2-5");
    CFG.custom_cash = 5; settings_apply(); CHECK(CFG.custom_cash == 100, "custom cash kept at least 100");
    settings_defaults(); settings_apply();

    /* feature switches */
    new_world(7, 8);
    int sti = 0; while (G.a[sti].crypto) sti++;
    int ci2 = G.nstocks + 1;
    Order fo = { 0 }; fo.asset = (uint8_t)ci2; fo.side = SIDE_BUY; fo.type = OT_MARKET; fo.qty = 1;
    CFG.f_crypto = 0;
    CHECK(!place_order(&fo, err, 64), "crypto off: buying a coin is refused (%s)", err);
    CFG.f_crypto = 1;
    fo.asset = (uint8_t)sti; fo.side = SIDE_SHORT; CFG.f_short = 0;
    CHECK(!place_order(&fo, err, 64), "shorting off: refused (%s)", err);
    CFG.f_short = 1;
    fo.side = SIDE_BUY; fo.type = OT_STOP; fo.stop = G.a[sti].price * 2; CFG.f_advorders = 0;
    CHECK(!place_order(&fo, err, 64), "advanced orders off: stop refused (%s)", err);
    CFG.f_advorders = 1;
    CFG.f_options = 0;
    CHECK(!opt_buy(sti, 1, opt_strike(sti, 0), opt_expiry(0), 1, err, 64), "options off: refused (%s)", err);
    CFG.f_options = 1;
    /* fees */
    fo.type = OT_MARKET; fo.qty = 10;
    double f0 = G.acc[0].fees; CFG.fees = FEE_NONE; place_order(&fo, err, 64);
    CHECK(G.acc[0].fees == f0, "no fees: none charged");
    f0 = G.acc[0].fees; CFG.fees = FEE_FLAT; place_order(&fo, err, 64);
    CHECK(fabs(G.acc[0].fees - f0 - 5) < 1e-6, "flat fee: 5 charged (%.2f)", G.acc[0].fees - f0);
    CFG.fees = FEE_PCT;
    /* no news, no corporate events */
    CFG.f_news = CFG.f_ipo = CFG.f_bankrupt = CFG.f_takeover = CFG.f_earnings = 0;
    int nb0 = G.n_bankrupt, ni0 = G.n_ipo;
    for (int i = 0; i < 600 * HOURS_PER_DAY; i++) sim_tick();
    int newsy = 0;
    for (int k = 0; k < G.news_n; k++) {
        const char *t = G.news[k].text;
        if (strstr(t, "EPS") || strstr(t, "bankrupt") || strstr(t, "IPO") || strstr(t, "acquired") || strstr(t, "Analysts")) newsy++;
    }
    CHECK(!newsy && G.n_bankrupt == nb0 && G.n_ipo == ni0, "news, earnings, IPOs, bankruptcies and takeovers off: none in 600 days");
    CFG.f_news = CFG.f_ipo = CFG.f_bankrupt = CFG.f_takeover = CFG.f_earnings = 1;
    /* splits off: prices may pass the cap; they print short */
    CFG.f_splits = 0;
    char pb[16]; fmt_price(pb, 1234567.0f);
    CHECK(!strcmp(pb, "1.23M"), "huge prices print short: %s", pb);
    CFG.f_splits = 1;
    CFG.short_nums = 1; char mb[24]; fmt_money(mb, 1234567.0);
    CHECK(!strcmp(mb, "$1.23M"), "short money format: %s", mb);
    CFG.short_nums = 0; fmt_money(mb, 12345.678);
    CHECK(!strcmp(mb, "$12,345.68"), "full money format: %s", mb);
    CFG.money_dec = 0; fmt_money(mb, 12345.678);
    CHECK(!strcmp(mb, "$12,346"), "no decimals: %s", mb);
    settings_defaults(); settings_apply();
    /* volatility setting */
    {
        double sd[3];
        for (int v = 0; v < 3; v++) {
            CFG.volatility = v; new_world(11, 0); CFG.f_news = 0;
            double s2 = 0; int nn = 0;
            for (int d = 0; d < 120; d++) {
                float p0 = G.a[0].price; for (int h = 0; h < HOURS_PER_DAY; h++) sim_tick();
                double r = log(G.a[0].price / p0); s2 += r * r; nn++;
            }
            sd[v] = sqrt(s2 / nn);
        }
        CHECK(sd[0] < sd[1] && sd[1] < sd[2], "volatility calm < normal < chaotic (%.4f %.4f %.4f)", sd[0], sd[1], sd[2]);
        settings_defaults(); settings_apply();
    }
    /* trade journal */
    plat_fremove("journal_trades.csv"); plat_fremove("journal_events.csv"); plat_fremove("journal_daily.csv");
    CFG.csv_on = 1; CFG.csv_every = CSV_WEEK;
    new_world(5, 4);
    Order jo = { 0 }; jo.asset = 0; jo.side = SIDE_BUY; jo.type = OT_MARKET; jo.qty = 10;
    place_order(&jo, err, 64); jo.side = SIDE_SELL; place_order(&jo, err, 64);
    opt_buy(0, 1, opt_strike(0, 0), opt_expiry(0), 1, err, 64);
    bank_deposit(0, 1000); bank_withdraw(0, 400);
    for (int i = 0; i < 10 * HOURS_PER_DAY; i++) sim_tick();
    journal_flush();
    {
        char line[512]; int rows = 0, opts = 0, worth = 0, evs = 0, bank = 0, cols = 1, wcols = 1;
        FILE *jf = fopen("sdcard/PicoMarket/journal_trades.csv", "r");
        if (jf) { while (fgets(line, sizeof line, jf)) { rows++; if (strstr(line, ",option,")) opts++;
                  if (rows == 2) for (char *c = line, q = 0; *c; c++) { if (*c == '"') q ^= 1; else if (*c == ',' && !q) cols++; } } fclose(jf); }
        jf = fopen("sdcard/PicoMarket/journal_daily.csv", "r");
        if (jf) { while (fgets(line, sizeof line, jf)) { worth++; if (worth == 3) for (char *c = line; *c; c++) wcols += *c == ','; } fclose(jf); }
        jf = fopen("sdcard/PicoMarket/journal_events.csv", "r");
        if (jf) { while (fgets(line, sizeof line, jf)) { evs++; if (strstr(line, ",bank deposit,") || strstr(line, ",bank withdrawal,")) bank++; } fclose(jf); }
        CHECK(rows >= 4 && opts == 1 && worth == 11 && cols == 19 && wcols == 20 && bank == 2,
              "journal: %d trade rows (%d option, %d cols), %d daily rows (%d cols), %d events (%d bank)",
              rows - 1, opts, cols, worth - 1, wcols, evs - 1, bank);
    }
    CFG.csv_on = 0;
    settings_defaults(); settings_apply();

    /* bank commands take the screen's short numbers: 1.5k ... 2t, 1qa */
    {
        new_world(9, 4); bank_setup(1);
        G.acc[0].cash = 5e15;
        run_command("deposit 1.5k 1"); double d1 = G.bk_dep[0];
        run_command("deposit 2T 2"); double d2 = G.bk_dep[1];
        run_command("deposit 1qa 3"); double d3 = G.bk_dep[2];
        run_command("withdraw 500 1"); double w1 = G.bk_dep[0];
        run_command("withdraw 1.5t 2"); double w2 = G.bk_dep[1];
        run_command("deposit 5x 4"); double bad = G.bk_dep[3];
        CHECK(d1 == 1500 && d2 == 2e12 && d3 == 1e15 && w1 == 1000 && fabs(w2 - 5e11) < 1 && bad == 0,
              "bank amounts: 1.5k 2T 1qa deposit, 500 and 1.5t withdraw, 5x refused (%.0f %.0f %.0f %.0f %.0f %.0f)", d1, d2, d3, w1, w2, bad);
    }

    /* buy and sell quantities take short numbers too */
    {
        new_world(9, 4); G.acc[0].cash = 1e12; CFG.fees = FEE_NONE;
        int ai = 0; while (G.a[ai].crypto || G.a[ai].bond || G.a[ai].etf) ai++;
        char cmd[64];
        snprintf(cmd, sizeof cmd, "buy %s 2.5k", G.a[ai].tk); run_command(cmd);
        for (int i = 0; i < 3; i++) sim_tick();
        double p1 = G.ppos[ai];
        snprintf(cmd, sizeof cmd, "sell %s 1K", G.a[ai].tk); run_command(cmd);
        for (int i = 0; i < 3; i++) sim_tick();
        double p2 = G.ppos[ai];
        snprintf(cmd, sizeof cmd, "buy %s 3zz", G.a[ai].tk); run_command(cmd);
        for (int i = 0; i < 3; i++) sim_tick();
        CHECK(p1 == 2500 && p2 == 1500 && G.ppos[ai] == 1500, "trade quantities: buy 2.5k, sell 1K, 3zz refused (%.0f %.0f %.0f)", p1, p2, G.ppos[ai]);
        settings_defaults(); settings_apply();
    }

    /* Actions: a deposit picked with Left/Right, no typing */
    {
        new_world(9, 4); bank_setup(1); U.ksel = 2; U.screen = SCR_BANK;
        key_bank('d');                 /* opens Actions at deposit, bank 3 */
        key_admin(K_RIGHT); key_admin(K_RIGHT);   /* 10k -> 20k -> 50k */
        key_admin(K_ENTER);
        double d = G.bk_dep[2];
        actions_open("buy", "at market");
        key_admin(K_DOWN); key_admin(K_RIGHT);   /* to Qty: 100 -> 200 */
        G.acc[0].cash += 1e7;
        key_admin(K_ENTER);
        for (int i = 0; i < 3; i++) sim_tick();
        CHECK(d == 50000 && G.ppos[U.cur] == 200 && U.screen == SCR_BANK, "actions: deposit 50k and buy 200 picked with Left/Right (%.0f, %.0f)", d, G.ppos[U.cur]);
    }

    /* this round: new admin commands, reinvested dividends, reversed sorts, rate shock */
    {
        new_world(22, 8);
        float y2 = G.m.y2, p10 = G.a[bond0() + 1].fair;
        run_command("/yield 10y 6");
        CHECK(fabsf(G.m.y10 - 0.06f) < 1e-5f && G.a[bond0() + 1].fair < p10 && G.m.y2 == y2, "admin yield 10y 6: GOV10 falls (%.1f to %.1f)", p10, G.a[bond0() + 1].fair);
        run_command("/invert");
        CHECK(G.m.y10 < G.m.y2, "admin invert puts 10Y below 2Y");
        run_command("/depeg -25");
        int sc = G.nstocks; while (!G.a[sc].stable) sc++;
        CHECK(fabsf(G.a[sc].price - 0.75f) < 0.01f, "admin depeg -25: stablecoin at %.3f", G.a[sc].price);
        run_command("/depeg 0");
        CHECK(fabsf(G.a[sc].price - 1) < 0.01f, "admin depeg 0 restores the peg");
        int coin = sc + 1; float s0 = G.a[coin].supply; char cmd[64];
        snprintf(cmd, sizeof cmd, "/unlock %s 20", G.a[coin].tk); run_command(cmd);
        CHECK(fabsf(G.a[coin].supply / s0 - 1.2f) < 1e-3f, "admin unlock adds 20%% supply");
        snprintf(cmd, sizeof cmd, "/bankrupt %s", G.a[bond0()].tk); run_command(cmd);
        CHECK(!G.a[bond0()].delisted, "admin bankrupt refuses a bond fund");
        /* rate shock: bonds and growth stocks lose when rates rise */
        int g = -1; for (int i = 0; i < G.nstocks; i++) if (g < 0 || G.a[i].growth > G.a[g].growth) g = i;
        CHECK(rate_shock(bond0() + 1, 0.01f) < -0.07f && rate_shock(g, 0.01f) < 0 && rate_shock(G.nstocks, 0.01f) == 0,
              "rate shock: GOV10 %.1f%%, top grower %.1f%%, coin 0", rate_shock(bond0() + 1, 0.01f) * 100, rate_shock(g, 0.01f) * 100);
        /* dividend reinvestment buys more instead of paying cash */
        CFG.drip = 2;
        int gb = bond0(); G.ppos[gb] = 1000; G.acc[0].cash = 1e6;
        double paid_cash = 0;
        for (int d = 0; d < 22 * HOURS_PER_DAY; d++) {
            double cb = G.acc[0].cash; float pb = (float)G.ppos[gb];
            sim_tick();
            if (G.ppos[gb] == pb && G.acc[0].cash - cb > 500) paid_cash += G.acc[0].cash - cb;   /* a cash payout */
        }
        CHECK(paid_cash == 0 && G.ppos[gb] > 1000, "reinvested bond interest: %.0f units now", G.ppos[gb]);
        CFG.drip = 0;
        /* sorting: the second press reverses */
        static int lst[MAX_ASSETS]; U.filter = F_ALL; U.sort = SORT_PRICE; U.sort_rev = 0;
        int n = visible_assets(lst); float hi0 = G.a[lst[0]].price;
        U.sort_rev = 1; visible_assets(lst); float lo0 = G.a[lst[0]].price;
        CHECK(hi0 >= lo0 && lo0 <= G.a[lst[n - 1]].price, "price sort high-lo then low-hi");
        U.sort = SORT_LIST; U.sort_rev = 0;
    }

    /* dividend reinvestment, checked end to end */
    {
        new_world(24, 8);
        char cmd[64];
        int st = 0; while (!is_stock(&G.a[st]) || G.a[st].price < 20) st++;
        CFG.fees = FEE_FLAT;                                   /* a $5 fee would eat a small dividend */
        snprintf(cmd, sizeof cmd, "/give %.5s 100", G.a[st].tk); run_command(cmd);
        CFG.drip = 1;
        double fees0 = G.acc[0].fees, u0 = total_units(st), avg0 = G.pavg[st];
        snprintf(cmd, sizeof cmd, "/dividend %.5s 2", G.a[st].tk); run_command(cmd);
        int day0 = G.day; while (G.day == day0) sim_tick();
        const LogEntry *e = &G.mylog[(G.mylog_head - 1 + MAX_MYLOG) % MAX_MYLOG];
        double dq = G.ppos[st] - 100;
        CHECK(dq > 0 && e->kind == 0 && e->side == SIDE_BUY && fabs(e->qty - dq) < 1e-4,
              "stock dividend reinvested: +%.3f shares, logged as a buy", dq);
        CHECK(fabs(dq * e->price - 200) <= e->price * 0.001 + 0.01, "reinvested amount = the dividend ($%.2f of $200.00)", dq * e->price);
        CHECK(G.acc[0].fees == fees0, "reinvesting is commission-free (fees %.2f -> %.2f)", fees0, G.acc[0].fees);
        CHECK(fabs(total_units(st) - u0) < 1e-3, "units conserved through reinvestment");
        double want_avg = (100 * avg0 + dq * e->price) / (100 + dq);
        CHECK(fabs(G.pavg[st] - want_avg) < want_avg * 1e-4, "average cost blends in the new shares (%.3f -> %.3f)", avg0, G.pavg[st]);
        /* off: the same dividend arrives as cash */
        CFG.drip = 0;
        double p1 = G.ppos[st], c1 = G.acc[0].cash;
        snprintf(cmd, sizeof cmd, "/dividend %.5s 2", G.a[st].tk); run_command(cmd);
        day0 = G.day; while (G.day == day0) sim_tick();
        CHECK(G.ppos[st] == p1 && G.acc[0].cash > c1 + p1 * 2 * 0.99, "reinvest off: paid as cash");
        /* whole-unit bond funds: small payouts are set aside until a full unit */
        CFG.drip = 2;
        int gb = bond0();
        snprintf(cmd, sizeof cmd, "/give %.5s 200", G.a[gb].tk); run_command(cmd);
        int set_aside = 0;
        for (int d = 0; d < 70; d++) {
            day0 = G.day; while (G.day == day0) sim_tick();
            if (G.drip_acc[gb] > 0) set_aside = 1;
        }
        double bp = G.ppos[gb];
        CHECK(bp >= 201 && bp == floor(bp) && set_aside && G.drip_acc[gb] < G.a[gb].price,
              "bond interest builds up, then buys whole units (%.0f units, $%.2f waiting)", bp, G.drip_acc[gb]);
        float acc = G.drip_acc[gb];
        save_game(4); G.drip_acc[gb] = 0; load_game(4);
        CHECK(fabsf(G.drip_acc[gb] - acc) < 0.01f, "money set aside to reinvest survives save and load");
        /* index funds count as stocks */
        CFG.drip = 1;
        int mk = etf0();
        snprintf(cmd, sizeof cmd, "/give %.5s 100", G.a[mk].tk); run_command(cmd);
        for (int d = 0; d < 22 && G.ppos[mk] == 100; d++) { G.a[mk].div_amt += 0.05f; day0 = G.day; while (G.day == day0) sim_tick(); }
        CHECK(G.ppos[mk] > 100, "index fund payout reinvested under Stocks (%.3f units)", G.ppos[mk]);
        CFG.drip = 0; CFG.fees = FEE_PCT;
    }

    /* partial purchases: stocks to 0.001, coins to 0.0001, bonds whole units only */
    {
        new_world(23, 8);
        int st = 0, cn = G.nstocks + 1, bd = bond0();
        char cmd[64];
        snprintf(cmd, sizeof cmd, "buy %.5s 2.5", G.a[st].tk); run_command(cmd);
        CHECK(fabs(G.ppos[st] - 2.5) < 1e-6, "bought 2.5 shares of %s", G.a[st].tk);
        snprintf(cmd, sizeof cmd, "buy %.5s $100", G.a[st].tk); run_command(cmd);
        double frac = G.ppos[st] - floor(G.ppos[st]);
        CHECK(frac > 0.0005, "$100 of a stock buys a fractional amount (%.3f)", G.ppos[st]);
        snprintf(cmd, sizeof cmd, "sell %.5s 0.75", G.a[st].tk); double p0 = G.ppos[st]; run_command(cmd);
        CHECK(fabs(G.ppos[st] - (p0 - 0.75)) < 1e-3, "sold 0.75 of a share");
        snprintf(cmd, sizeof cmd, "buy %s 0.0125", G.a[cn].tk); run_command(cmd);
        CHECK(fabs(G.ppos[cn] - 0.0125) < 1e-6, "bought 0.0125 of a coin");
        snprintf(cmd, sizeof cmd, "buy %s 3.7", G.a[bd].tk); run_command(cmd);
        CHECK(G.ppos[bd] == 3, "bonds trade in whole units (3.7 asked, %.1f bought)", G.ppos[bd]);
        snprintf(cmd, sizeof cmd, "buy %s 0.5", G.a[bd].tk); double b0 = G.ppos[bd]; run_command(cmd);
        CHECK(G.ppos[bd] == b0, "half a bond unit is refused");
        char q[16]; fmt_qty(q, &G.a[st], 2.5f);
        CHECK(!strcmp(q, "2.5"), "fractional shares display as %s", q);
    }

    /* admin commands, through the command line */
    {
        new_world(21, 8);
        int t = 0; while (G.a[t].crypto) t++;
        char cmd[64];
        double ix0 = index_value(0);
        run_command("/crash 30");
        CHECK(index_value(0) < ix0 * 0.9, "admin crash drops the index (%.0f%%)", (index_value(0) / ix0 - 1) * 100);
        run_command("/boom 30");
        Order bo = { 0 }; bo.asset = (uint8_t)t; bo.side = SIDE_BUY; bo.type = OT_MARKET; bo.qty = 100;
        snprintf(cmd, sizeof cmd, "/unhalt %s", G.a[t].tk); run_command(cmd);
        double cash0 = G.acc[0].cash; place_order(&bo, err, 64);
        CHECK(G.ppos[t] == 100, "bought 100 after admin unhalt: %s", err);
        run_command("/undo");
        CHECK(G.ppos[t] == 0 && fabs(G.acc[0].cash - cash0) < 1e-6, "admin undo reverses the last trade");
        double u0 = total_units(t);
        snprintf(cmd, sizeof cmd, "/give %s 300", G.a[t].tk); run_command(cmd);
        CHECK(G.ppos[t] == 300 && fabs(total_units(t) - u0) < 1e-3, "admin give adds shares, units conserved");
        double e0 = equity_of(0); float p0 = G.a[t].price;
        snprintf(cmd, sizeof cmd, "/split %s 3", G.a[t].tk); run_command(cmd);
        CHECK(G.ppos[t] == 900 && fabs(equity_of(0) - e0) < e0 * 1e-4 && fabs(G.a[t].price * 3 - p0) < p0 * 0.01f, "admin split 3-for-1 keeps equity");
        snprintf(cmd, sizeof cmd, "/split %s 1:3", G.a[t].tk); run_command(cmd);
        CHECK(fabs(G.ppos[t] - 300) < 1e-3, "admin reverse split 1:3");
        snprintf(cmd, sizeof cmd, "/rename %s ZZZZ Zed Corp", G.a[t].tk); run_command(cmd);
        CHECK(find_asset("ZZZZ") == t && !strcmp(G.a[t].name, "Zed Corp"), "admin rename");
        run_command("/clear");
        int any = 0; for (int i = 0; i < G.nassets; i++) if (G.ppos[i] != 0) any = 1;
        CHECK(!any && fabs(total_units(t) - u0) < 1e-3, "admin clear closes everything, units conserved");
        int nb = G.nbrokers;
        run_command("/broker add whale");
        CHECK(G.nbrokers == nb + 1 && G.acc[nb + 1].strat == ST_WHALE, "admin broker add whale: %s", G.acc[nb + 1].name);
        for (int i = 0; i < 70; i++) sim_tick();
        char first[22]; sscanf(G.acc[1].name, "%21s", first);
        snprintf(cmd, sizeof cmd, "/broker %s remove", first); run_command(cmd);
        any = 0; for (int i = 0; i < G.nassets; i++) if (pos_of(1, i) != 0) any = 1;
        CHECK(!G.acc[1].active && !any, "admin broker remove liquidates %s", G.acc[1].name);
        int d0 = G.day; run_command("/skip 5");
        CHECK(G.day == d0 + 5, "admin skip 5 days");
        run_command("/freeze");
        float fp[MAX_ASSETS]; for (int i = 0; i < G.nassets; i++) fp[i] = G.a[i].price;
        for (int i = 0; i < 30; i++) sim_tick();
        int moved = 0; for (int i = 0; i < G.nassets; i++) if (G.a[i].price != fp[i]) moved++;
        CHECK(G.frozen && !moved, "admin freeze holds every price (%d moved)", moved);
        run_command("/freeze");
        snprintf(cmd, sizeof cmd, "/bankrupt %s", G.a[t].tk); run_command(cmd);
        run_command("/ipo");
        CHECK(!G.a[t].delisted, "admin ipo fills the empty slot: %s", G.a[t].tk);
        run_command("/phase trough"); run_command("/rate 9");
        CHECK(G.m.phase == PH_TROUGH && fabs(G.m.rate - 0.09f) < 1e-6, "admin phase and rate");
        CHECK(G.cheated >= 15, "admin commands counted (%d)", G.cheated);
        CHECK(save_game(6) > 0 && load_game(6) == 1 && G.cheated >= 15, "admin game saves and loads");
        delete_save(6);
    }
    {   /* futures & currencies */
        printf("futures & currencies:\n");
        new_world(77, 24);
        CFG.fees = FEE_PCT; G.freetrade = 0;
        char m[64];
        for (int i = 0; i < NUM_DRV; i++) printf("   %-7s %10.4f\n", DRV_TK[i], drv_price(i));
        double e0 = equity_of(0), c0 = G.acc[0].cash;
        CHECK(drv_trade(D_OIL, 2, m, sizeof m) && G.d[D_OIL].qty == 2, "buy 2 oil futures: %s", m);
        double fee = c0 - G.acc[0].cash;
        CHECK(fabs(fee - 5.0) < 1e-6, "fee $2.50 a contract (%.2f)", fee);
        CHECK(free_cash(0) < G.acc[0].cash - 0.1 * 2 * 100 * drv_price(D_OIL), "margin is held against free cash");
        double spread_cost = e0 - fee - equity_of(0);
        CHECK(spread_cost >= 0 && spread_cost < 2 * 100 * drv_price(D_OIL) * 0.001, "equity drops only by the spread (%.2f)", spread_cost);
        /* run a few days: equity must track cash + open variation exactly */
        for (int k = 0; k < 7 * 4; k++) sim_tick();
        double want = G.acc[0].cash + long_value(0) - short_value(0) + drv_unreal();
        CHECK(fabs(equity_of(0) - want) < 1e-6, "equity = cash + open variation after daily settlement");
        float exitp = drv_fill_price(D_OIL, 0), avg = G.d[D_OIL].avg;
        double before = G.acc[0].cash + drv_unreal() - drv_pnl(D_OIL, 2, G.d[D_OIL].mark, G.d[D_OIL].mark);
        (void)before;
        double eq_pre = equity_of(0);
        CHECK(drv_trade(D_OIL, -2, m, sizeof m) && G.d[D_OIL].qty == 0, "sell them back: %s", m);
        CHECK(fabs(equity_of(0) - (eq_pre - (drv_price(D_OIL) - exitp) * 200 - 5.0)) < 0.01, "closing costs only spread and fee");
        CHECK(G.rv_n == 1 && fabs(G.rv_recent[0].pnl - (exitp - avg) * 200) < 0.5, "trade review records the round trip (%.2f)", G.rv_recent[0].pnl);
        /* margin refusal */
        CHECK(!drv_trade(D_PX, 1000, m, sizeof m) && G.d[D_PX].qty == 0, "too big a position is refused: %s", m);
        /* FX carry: long the higher-yielding currency earns it */
        G.d[D_EUR].carry = G.m.rate + 0.02f;
        drv_trade(D_EUR, 100000, m, sizeof m);
        G.frozen = 1;                       /* prices stand still: only carry moves cash */
        float gapr = G.d[D_EUR].carry - G.m.rate;
        while (G.hour) sim_tick();
        double c1 = G.d[D_EUR].paid; double expect = drv_notional(D_EUR, 100000, drv_price(D_EUR)) * gapr / DAYS_PER_YEAR;
        expect += drv_pnl(D_EUR, 100000, G.d[D_EUR].mark, drv_price(D_EUR));
        for (int k = 0; k < HOURS_PER_DAY; k++) sim_tick();
        CHECK(fabs(G.d[D_EUR].paid - c1 - expect) < 0.05 && expect > 0, "EUR/USD long earns the rate gap: %.2f a day", G.d[D_EUR].paid - c1);
        G.frozen = 0;
        drv_trade(D_EUR, -100000, m, sizeof m);
        /* USD/JPY P&L is converted from yen */
        CHECK(fabs(drv_pnl(D_JPY, 1000, 150, 151) - 1000.0 / 151) < 1e-6, "USD/JPY profit converted from yen");
        /* expiry roll: position survives, settled to spot, basis paid */
        CFG.fut_roll = 1;
        drv_trade(D_GOLD, 1, m, sizeof m);
        int d0 = G.day;
        while (drv_days_left() != FUT_CYCLE || G.day == d0) sim_tick();
        CHECK(G.d[D_GOLD].qty == 1, "gold future rolled at expiry");
        CFG.fut_roll = 0;
        d0 = G.day;
        while (drv_days_left() != FUT_CYCLE || G.day == d0) sim_tick();
        CHECK(G.d[D_GOLD].qty == 0, "without roll it settles and closes");
        /* save / load keeps open positions and the review */
        drv_trade(D_GBP, 5000, m, sizeof m);
        uint32_t h1 = state_hash();
        CHECK(save_game(6) > 0 && load_game(6) == 1 && state_hash() == h1, "futures and review survive save/load");
        delete_save(6);
        /* margin call */
        G.acc[0].cash = 2000; drv_trade(D_GBP, -5000, m, sizeof m);
        G.d[D_PX].qty = 5; G.d[D_PX].mark = drv_price(D_PX) * 1.2;
        sim_tick();
        CHECK(G.d[D_PX].qty == 0, "margin call closes the position");
        /* long-run behaviour */
        new_world(78, 24);
        float lo[NUM_DRV], hi[NUM_DRV];
        for (int i = 0; i < NUM_DRV; i++) lo[i] = hi[i] = drv_price(i);
        for (int k = 0; k < 500 * HOURS_PER_DAY; k++) {
            sim_tick();
            for (int i = 0; i < NUM_DRV; i++) { float p = drv_price(i); if (p < lo[i]) lo[i] = p; if (p > hi[i]) hi[i] = p; }
        }
        int sane = 1;
        for (int i = 0; i < NUM_DRV; i++) {
            printf("   %-7s 500 days: %10.4f .. %10.4f, now %10.4f\n", DRV_TK[i], lo[i], hi[i], drv_price(i));
            if (!(hi[i] / lo[i] < (i < NUM_FUT ? 8 : 2.5f))) sane = 0;
        }
        CHECK(sane, "prices stay in believable ranges over 500 days");
    }
    {   /* rumours and tips */
        new_world(79, 24);
        int made = 0, ins = 0, reveal = 0;
        for (int k = 0; k < 400 * HOURS_PER_DAY; k++) {
            sim_tick();
            for (int t = 0; t < MAX_TIPS; t++) if (G.tips[t].active) { made |= 1; if (G.tips[t].insider) ins = 1; }
        }
        for (int t = 0; t < G.news_n; t++) if (strstr(G.news[t].text, "denies") || strstr(G.news[t].text, "warns") || strstr(G.news[t].text, "wins") || strstr(G.news[t].text, "acquired")) reveal = 1;
        CHECK(made && ins, "rumours and insider tips appear");
        (void)reveal;
        /* force an insider tip, trade on it, and expect a probe and a fine */
        int ai = 0; while (G.a[ai].delisted) ai++;
        Tip *t = &G.tips[0];
        memset(G.tips, 0, sizeof G.tips);
        t->active = 1; t->asset = (uint8_t)ai; t->insider = 1; t->truth = 1; t->kind = 1; t->dir = 1; t->size = 0.15f;
        t->reveal = (int16_t)(G.day + 1); t->pos0 = G.ppos[ai];
        G.acc[0].cash = 1e7;
        char e2[64]; float av;
        Order bo = {0}; bo.owner = 0; bo.asset = ai; bo.side = SIDE_BUY; bo.type = OT_MARKET; bo.qty = 20000;
        place_order(&bo, e2, 64);
        printf("   bought on the tip: %s (pos %.0f)\n", e2, G.ppos[ai]);
        (void)av;
        uint16_t pr0 = G.n_probes;
        while (t->active && t->stage == 0) sim_tick();
        float made_on_tip = t->profit;
        CHECK(made_on_tip > 250, "acting on the true tip made %.0f", made_on_tip);
        if (t->stage == 1) {
            CHECK(G.n_probes == pr0 + 1, "regulators open a probe");
            uint16_t f0 = G.n_fines; double fz = G.fines;
            while (t->active) sim_tick();
            if (G.n_fines > f0) CHECK(fabs(G.fines - fz - (2.0 * made_on_tip + 5000)) < 1, "fined twice the profit plus costs (%.0f)", G.fines - fz);
            else CHECK(1, "probe dropped without a fine (25%% chance)");
        } else CHECK(1, "no probe this time (chance)");
    }
    {   /* profit tax */
        printf("profit tax:\n");
        new_world(81, 24);
        CFG.f_tax = 1; CFG.tax_rate = 20; CFG.tax_lt_rate = 10; CFG.tax_lt_days = 252; CFG.tax_when = 0; CFG.tax_income = 1;
        double c0 = G.acc[0].cash;
        G.rv_open[0] = G.day * HOURS_PER_DAY;          /* held since today: short-term */
        tax_gain(0, 0, 1000);
        CHECK(fabs(c0 - G.acc[0].cash - 200) < 1e-6 && fabs(G.tax_paid - 200) < 1e-6, "20%% on a $1,000 short-term gain");
        tax_gain(0, 0, -600);
        c0 = G.acc[0].cash; tax_gain(0, 0, 1000);
        CHECK(fabs(c0 - G.acc[0].cash - 80) < 1e-6 && G.tax_carry == 0, "a $600 loss offsets the next gain (tax %.2f)", c0 - G.acc[0].cash);
        int32_t dsave = G.day; G.day = 400;
        G.rv_open[1] = (G.day - 300) * HOURS_PER_DAY;  /* held 300 days: long-term */
        c0 = G.acc[0].cash; tax_gain(1, 1, 1000);
        CHECK(fabs(c0 - G.acc[0].cash - 100) < 1e-6, "10%% once held past 252 days");
        CFG.tax_lt_days = 0;
        c0 = G.acc[0].cash; tax_gain(1, 1, 1000);
        CHECK(fabs(c0 - G.acc[0].cash - 200) < 1e-6, "long-term rate off: 20%% again");
        CFG.tax_lt_days = 252;
        CFG.tax_lt_days = 252;
        c0 = G.acc[0].cash; tax_income(0, 500);
        CHECK(fabs(c0 - G.acc[0].cash - 100) < 1e-6, "dividends taxed at 20%%");
        CFG.f_tax = 0;
        c0 = G.acc[0].cash; tax_gain(0, 0, 1000); tax_income(0, 500);
        CHECK(c0 == G.acc[0].cash, "tax off: nothing taken");
        /* once a year */
        CFG.f_tax = 1; CFG.tax_when = 1; G.tax_carry = 0;
        G.rv_open[0] = G.day * HOURS_PER_DAY;
        tax_gain(0, 0, 3000); tax_gain(1, 1, 2000); tax_gain(0, 0, -1000);
        G.day = dsave; G.rv_open[0] = G.rv_open[1] = -1;
        CHECK(fabs(tax_due() - (2000 * 0.20 + 2000 * 0.10)) < 1e-6, "yearly: st 3000-1000 at 20%% + lt 2000 at 10%% = %.0f", tax_due());
        c0 = G.acc[0].cash; double due = tax_due();
        CFG.tax_income = 0;
        while ((G.day + 1) % DAYS_PER_YEAR != 0 || G.hour != HOURS_PER_DAY - 1) { sim_tick(); }
        double before = G.acc[0].cash; sim_tick();
        CHECK(G.tax_st_year == 0 && G.tax_lt_year == 0 && G.tax_paid >= 600 + due - 1, "year-end bill paid (%.0f)", due);
        (void)before; (void)c0;
        tax_gain(0, 0, -5000);
        while ((G.day + 1) % DAYS_PER_YEAR != 0 || G.hour != HOURS_PER_DAY - 1) sim_tick();
        sim_tick();
        CHECK(fabs(G.tax_carry - 5000) < 1, "a losing year carries the loss forward (%.0f)", G.tax_carry);
        /* a real trade, taxed on each sale */
        CFG.tax_when = 0; G.tax_carry = 0; G.acc[0].cash = 1e6;
        int ai = 0; while (G.a[ai].delisted) ai++;
        int tk0 = CFG.f_takeover, bk0 = CFG.f_bankrupt, tp0 = CFG.f_tips; CFG.f_takeover = CFG.f_bankrupt = CFG.f_tips = 0; memset(G.tips, 0, sizeof G.tips);   /* keep the stock listed */
        char e[64]; Order o = {0}; o.owner = 0; o.asset = ai; o.side = SIDE_BUY; o.type = OT_MARKET; o.qty = 1000;
        place_order(&o, e, 64);
        for (int k = 0; k < 20; k++) sim_tick();
        double tp = G.tax_paid; uint32_t n0 = G.rv_n;
        o.side = SIDE_SELL; place_order(&o, e, 64);
        float pnl = G.rv_recent[0].pnl;
        CHECK(G.rv_n == n0 + 1 && (pnl > 0 ? fabs(G.tax_paid - tp - pnl * 0.2) < 0.05 : fabs(G.tax_carry + pnl) < 0.05),
              "selling %s: P&L %.2f, tax %.2f", G.a[ai].tk, pnl, G.tax_paid - tp);
        CFG.f_takeover = tk0; CFG.f_bankrupt = bk0; CFG.f_tips = tp0;
        uint32_t h = state_hash();
        CHECK(save_game(6) > 0 && load_game(6) == 1 && state_hash() == h, "tax state survives save/load");
        delete_save(6);
        CFG.f_tax = 0;
    }
    {   /* heatmap fills its area */
        new_world(80, 40);
        U.screen = SCR_HEAT; U.heat_mode = 0; scr_heat();
        CHECK(1, "heatmap draws");
        CFG.f_crypto = CFG.f_bonds = 1;
        key_heat('t'); scr_heat(); int m1 = U.heat_mode;
        key_heat('t'); scr_heat(); int m2 = U.heat_mode;
        key_heat('t'); int m3 = U.heat_mode;
        CHECK(m1 == 1 && m2 == 2 && m3 == 0, "T cycles the heatmap: stocks, crypto, bonds, stocks");
        CFG.f_crypto = 0; key_heat('t'); int m4 = U.heat_mode;
        CFG.f_bonds = 0; key_heat('t'); int m5 = U.heat_mode;
        CHECK(m4 == 2 && m5 == 0, "views turned off in Settings are skipped");
        CFG.f_crypto = CFG.f_bonds = 1;
    }
    {   /* scenarios and challenges */
        char err[64];
        for (int id = 0; id < NUM_SCEN; id++) {
            scn_start(id);
            CHECK(G.scn.kind == SK_SCENARIO && G.scn.id == id && G.scn.state == SS_RUNNING && G.scn.start_eq > 0,
                  "scenario %d (%s) starts: equity %.0f, %d days", id + 1, SCEN_NAME[id], G.scn.start_eq, G.scn.days);
        }
        scn_start(1);
        int c = G.nstocks + 1; double u = total_units(c);
        CHECK(G.ppos[c] > 0 && G.acc[0].cash < G.scn.start_eq * 0.2, "crypto winter starts in coins (cash %.0f)", G.acc[0].cash);
        for (int d = 0; d < 30 * HOURS_PER_DAY; d++) sim_tick();
        CHECK(fabs(total_units(c) - u) < 1e-3, "coins handed out at the start are conserved");
        scn_start(3);
        CHECK(fabs(G.scn.start_eq - 1000) < 1, "small account starts with 1,000");
        scn_challenge(123456);
        Scn s1 = G.scn; uint32_t seed1 = G.seed;
        scn_challenge(123456);
        CHECK(!memcmp(&s1, &G.scn, sizeof s1) && seed1 == G.seed, "same code, same challenge (goal %d, %d days)", G.scn.goal, G.scn.days);
        scn_challenge(654321);
        CHECK(G.seed != seed1 || G.scn.goal != s1.goal || G.scn.days != s1.days, "another code, another challenge");
        int seen[NUM_GL] = {0}, restr = 0;
        for (uint32_t k = 100000; k < 100200; k++) { scn_challenge(k); seen[G.scn.goal] = 1; restr |= G.scn.restr; }
        int ng = 0; for (int g = 0; g < NUM_GL; g++) ng += seen[g];
        CHECK(ng == NUM_GL && restr == (R_SHORT | R_CRYPTO | R_OPTS | R_FUT), "200 codes use all %d goals and every rule", ng);
        /* rules are enforced */
        scn_challenge(100000);
        G.scn.restr = R_SHORT | R_CRYPTO | R_OPTS | R_FUT;
        Order o = {0}; o.owner = 0; o.asset = 0; o.side = SIDE_SHORT; o.type = OT_MARKET; o.qty = 10;
        CHECK(!place_order(&o, err, 64), "no-shorting rule: %s", err);
        int coin = -1; for (int i = 0; i < G.nassets; i++) if (G.a[i].crypto && !G.a[i].stable) { coin = i; break; }
        o.asset = coin; o.side = SIDE_BUY; o.qty = 1;
        CHECK(!place_order(&o, err, 64), "no-crypto rule: %s", err);
        CHECK(!opt_buy(0, 1, opt_strike(0, 0), opt_expiry(0), 1, err, 64), "no-options rule: %s", err);
        CHECK(!drv_trade(D_OIL, 1, err, 64), "no-futures rule: %s", err);
        o.asset = 0; o.qty = 10;
        CHECK(place_order(&o, err, 64), "buying stocks is still allowed");
        /* a goal is decided, and survives a save */
        scn_start(3);
        G.acc[0].cash = 200000;
        sim_tick_day();
        CHECK(G.scn.state == SS_WON && G.scn.final > 90, "small account won when 100,000 is reached (%+.0f%%)", G.scn.final * 100);
        scn_start(4);
        G.scn.days = 2;
        for (int d = 0; d < 3; d++) sim_tick_day();
        CHECK(G.scn.state != SS_RUNNING, "beat the funds is decided when time runs out (%s, rank %d)", G.scn.state == SS_WON ? "won" : "lost", scn_rank());
        scn_start(0);
        for (int d = 0; d < 9; d++) sim_tick_day();
        CHECK(G.scn.state == SS_LOST, "rate shock: sitting in cash loses (invested %.0f%%)", scn_invested() * 100);
        scn_start(0);
        { int m = -1; for (int i = etf0(); i < G.nassets; i++) if (G.a[i].etf_sec == 255) m = i;
          Order b = {0}; b.owner = 0; b.asset = m; b.side = SIDE_BUY; b.type = OT_MARKET; b.qty = (float)(85000 / G.a[m].price);
          place_order(&b, err, 64); }
        for (int d = 0; d < 9; d++) sim_tick_day();
        CHECK(G.scn.state == SS_RUNNING && scn_invested() > 0.75, "rate shock: invested in MKT keeps going (%.0f%%)", scn_invested() * 100);
        scn_challenge(222222);
        G.scn.floor = 0.9f;
        G.acc[0].cash = 50000;
        sim_tick_day();
        CHECK(G.scn.state == SS_LOST, "falling below the floor loses");
        scn_start(2);
        for (int d = 0; d < 5; d++) sim_tick_day();
        Scn keep = G.scn;
        int sl = save_game(7) && load_game(7) > 0;
        { const uint8_t *x = (const uint8_t *)&keep, *y = (const uint8_t *)&G.scn;
          for (size_t i = 0; i < sizeof keep; i++) if (x[i] != y[i]) { printf("  scn differs at byte %zu\n", i); break; } }
        CHECK(sl && !memcmp(&keep, &G.scn, sizeof keep), "the goal survives save/load");
        delete_save(7);
    }
    {   /* the player's own scenarios and challenges */
        Custom c, d; char code[32], fn[40];
        custom_builtin(0, &c);
        share_encode(&c, code, sizeof code);
        CHECK(share_decode(code, &d) && d.seed == c.seed && d.rate == c.rate && d.infl == c.infl && d.curve == 2 &&
              d.goal == c.goal && d.inv == c.inv && d.phase == c.phase, "share code round trip: %s", code);
        char bad[32]; snprintf(bad, sizeof bad, "%s", code); bad[3] = bad[3] == 'A' ? 'B' : 'A';
        CHECK(!share_decode(bad, &d), "a mistyped share code is rejected");
        for (char *p = code; *p; p++) *p = (char)tolower(*p);
        CHECK(share_decode(code, &d), "share codes work in lower case");
        int n0 = custom_count();
        custom_default(&c);
        snprintf(c.name, sizeof c.name, "Test crash"); snprintf(c.desc, sizeof c.desc, "A test, with commas, 50%% and = signs.");
        c.type = CT_SCEN; c.seed = 4242; c.phase = PH_CONTRACTION; c.rate = 20; c.infl = 4; c.curve = 1;
        c.cmood = 2; c.distress = 5; c.cpct = 3; c.goal = GL_END; c.tv = 3; c.months = 9; c.restr = R_OPTS | R_FUT; c.inv = 10; c.flr = 12;
        CHECK(custom_save(&c) && custom_count() == n0 + 1, "a custom scenario is saved to Challenges/");
        CHECK(custom_load("Test crash.scn", &d) && !strcmp(d.desc, c.desc) && d.seed == 4242 && d.phase == PH_CONTRACTION &&
              d.rate == 20 && d.infl == 4 && d.curve == 1 && d.cmood == 2 && d.distress == 5 && d.cpct == 3 && d.goal == GL_END &&
              d.tv == 3 && d.months == 9 && d.restr == (R_OPTS | R_FUT) && d.inv == 10 && d.flr == 12, "and loads back the same");
        int found = 0;
        for (int i = 0; i < custom_count(); i++) if (custom_nth(i, fn, sizeof fn) && !strcmp(fn, "Test crash.scn")) found = 1;
        CHECK(found, "it is listed in the folder");
        scn_apply(&d, SK_CUSTOM, 1);
        CHECK(G.scn.kind == SK_CUSTOM && G.m.phase == PH_CONTRACTION && fabsf(G.m.rate - 0.05f) < 1e-4f && !G.m.inverted &&
              G.m.c_bull == 0 && G.scn.invest == 50 && fabsf(G.scn.floor - 0.6f) < 1e-4f && G.scn.days == 189,
              "it starts with its conditions (rate %.2f%%, %d days)", G.m.rate * 100, G.scn.days);
        int held = 0; for (int i = 0; i < G.nassets; i++) if (G.a[i].crypto && G.ppos[i] > 0) held++;
        CHECK(held > 0 && G.acc[0].cash < G.scn.start_eq * 0.75, "30%% starts in coins (%d coins)", held);
        CHECK(scn_forbids(R_OPTS) && scn_forbids(R_FUT) && !scn_forbids(R_SHORT), "its rules apply");
        custom_load("Test crash.scn", &d);
        CHECK(d.tried == 1, "starting it counts a try in the file");
        G.scn.days = 1; G.scn.floor = 0; G.scn.restr &= ~R_INVEST; G.scn.target = 0.01f;
        sim_tick_day(); sim_tick_day();
        custom_load("Test crash.scn", &d);
        CHECK(G.scn.state == SS_WON && d.won == 1, "a win is recorded in its file (best %+.1f%%)", d.best);
        Scn keep = G.scn;
        CHECK(save_game(7) && load_game(7) > 0 && !strcmp(G.scn.def.name, "Test crash") && G.scn.def.cpct == 3 &&
              !memcmp(&keep, &G.scn, sizeof keep), "the definition survives a saved game");
        delete_save(7);
        c.type = CT_CHAL; snprintf(c.name, sizeof c.name, "Test chal");
        custom_save(&c);
        custom_load("Test chal.chal", &d);
        CHECK(d.type == CT_CHAL && d.cpct == 0 && d.phase == CX_ANY_PHASE, "a challenge file has no starting conditions");
        custom_delete(&c);
        snprintf(c.name, sizeof c.name, "Test crash"); c.type = CT_SCEN;
        CHECK(custom_delete(&c) && custom_count() == n0, "deleting removes the files");
        custom_from_code(123456, &c); share_encode(&c, code, sizeof code);
        scn_challenge(123456); Scn a1 = G.scn;
        share_decode(code, &d); scn_apply(&d, SK_CUSTOM, 0);
        CHECK(a1.goal == G.scn.goal && a1.target == G.scn.target && a1.days == G.scn.days && a1.restr == G.scn.restr,
              "a coded challenge's share code gives the same challenge");
    }
    {   /* the market model: drift after earnings, index changes, contagion, flash crashes, surprises, inflation */
        new_world(77, 16);
        int ai = 1; Asset *a = &G.a[ai];
        CHECK(fabs(price_level() - 1) < 1e-9, "the price level starts at 1");
        force_earnings(ai);
        CHECK(a->pead != 0 && (a->pead > 0) == (a->news_sig > 0), "earnings leave a drift in the same direction (%+d bp)", a->pead);
        a->pead = 2000; a->drift_gap = 0; float p0 = a->mid;
        int sh = 0; for (int h = 0; h < 140; h++) { float f = a->fair; sim_tick(); a->fair = f; sh++; }
        (void)p0; (void)sh;
        CHECK(a->pead < 2000, "the drift fades day by day (%d bp left)", a->pead);
        int m = -1; for (int i = etf0(); i < G.nassets; i++) if (G.a[i].etf_sec == 255) m = i;
        Asset *mk = &G.a[m];
        CHECK(etf_holds(mk, &G.a[2]), "MKT holds a listed stock");
        force_crisis(2);
        CHECK(!etf_holds(mk, &G.a[2]) && !in_index(&G.a[2]), "a stock in a debt crisis leaves the index");
        int seen = 0; for (int k = 0; k < G.news_n; k++) if (strstr(G.news[k].text, "dropped from the MKT index")) seen = 1;
        CHECK(seen, "and the news says index funds must sell");
        /* contagion: a bankruptcy marks down the rest of its sector */
        int sec = G.a[3].sector; double before = 0, after = 0; int n = 0;
        for (int i = 0; i < G.nstocks; i++) if (i != 3 && G.a[i].sector == sec && !G.a[i].delisted) { before += log(G.a[i].mid); n++; }
        force_bankrupt(3);
        for (int i = 0; i < G.nstocks; i++) if (i != 3 && G.a[i].sector == sec && !G.a[i].delisted) after += log(G.a[i].mid);
        CHECK(n == 0 || after < before, "a bankruptcy drags its sector down (%d stocks, %+.1f%%)", n, n ? (exp((after - before) / n) - 1) * 100 : 0);
        /* flash crash: thin book, wide spread */
        float sp0 = ask_of(&G.a[5]) / bid_of(&G.a[5]) - 1, l0 = lvl_size(&G.a[5]);
        G.m.flash = 1;
        float sp1 = ask_of(&G.a[5]) / bid_of(&G.a[5]) - 1, l1 = lvl_size(&G.a[5]);
        G.m.flash = 0;
        CHECK(sp1 > sp0 * 4 && l1 < l0 * 0.2f, "a flash crash widens spreads (x%.1f) and thins the book (x%.2f)", sp1 / sp0, l1 / l0);
        double i0 = index_value(0);
        G.m.flash = 3; G.hour = 1; sim_tick(); double i1 = index_value(0);   /* counts down to 2: the crash hour */
        sim_tick(); sim_tick(); double i2 = index_value(0);
        CHECK(i1 < i0 * 0.97 && i2 > i1, "it knocks stocks down (%+.1f%%), and most of it comes back (%+.1f%%)", (i1 / i0 - 1) * 100, (i2 / i0 - 1) * 100);
        /* a rate surprise: expected hold, the bank hikes */
        while (G.day % 42 != 19) { for (int h = 0; h < HOURS_PER_DAY; h++) sim_tick(); }
        G.m.exp_d = -0.0025f;                 /* markets expect a cut */
        double s0 = index_value(0); float r0 = G.m.rate;
        for (int h = 0; h < 2 * HOURS_PER_DAY; h++) { sim_tick(); if (G.day % 42 == 20 && G.hour == HOURS_PER_DAY - 1) G.m.exp_d = -0.0025f; }
        int surpr = 0; for (int k = 0; k < G.news_n; k++) if (strstr(G.news[k].text, "A surprise: markets had expected a 0.25% cut")) surpr = 1;
        CHECK(surpr && G.m.rate >= r0 - 0.0026f, "a meeting that disappoints a cut is flagged as a surprise (index %+.1f%%)", (index_value(0) / s0 - 1) * 100);
        for (int d = 0; d < 252; d++) for (int h = 0; h < HOURS_PER_DAY; h++) sim_tick();
        CHECK(price_level() > 1.005 && price_level() < 1.15, "a year of inflation raises the price level to %.3f", price_level());
        double cpi = G.cpi;
        CHECK(save_game(7) && load_game(7) > 0 && G.cpi == cpi, "the price level survives a save");
        delete_save(7);
    }
    {   /* selling everything leaves nothing behind, even below a whole lot */
        new_world(78, 16);
        G.acc[0].cash = 1e6;
        int si = 2; Asset *a = &G.a[si];
        int ci = -1; for (int i = 0; i < G.nassets; i++) if (G.a[i].crypto && !G.a[i].stable && (ci < 0 || G.a[i].price < G.a[ci].price)) ci = i;
        char err[64];
        Order o = {0}; o.owner = 0; o.type = OT_MARKET; o.side = SIDE_SELL;
        G.ppos[si] = 10.0004; G.pavg[si] = a->price;
        o.asset = si; o.qty = 10; place_order(&o, err, 64);
        CHECK(G.ppos[si] == 0, "selling 10 of 10.0004 shares closes the position (%.6g left)", G.ppos[si]);
        G.ppos[si] = 0.0001; G.pavg[si] = a->price;
        o.qty = 0.0001f;
        CHECK(place_order(&o, err, 64) && G.ppos[si] == 0, "a 0.0001-share sliver can be sold: %s", err);
        G.ppos[si] = 10.0004; G.pavg[si] = a->price;
        o.qty = 5; place_order(&o, err, 64);
        CHECK(fabs(G.ppos[si] - 5.0004) < 1e-4, "selling part still sells only that part (%.4f left)", G.ppos[si]);
        Order l = o; l.type = OT_LIMIT; l.price = bid_of(a) * 0.99f; l.qty = 5; l.gtc = 1;
        place_order(&l, err, 64); process_orders();
        CHECK(G.ppos[si] == 0, "a limit order for all of it closes it too (%.6g left)", G.ppos[si]);
        double big = G.a[ci].price * 100 < 2e5 ? 100.5 : 0.50005;
        G.ppos[ci] = big; G.pavg[ci] = G.a[ci].price;
        o.asset = ci; o.qty = (float)G.ppos[ci]; place_order(&o, err, 64);
        CHECK(G.ppos[ci] == 0, "selling all of %.5g %s leaves nothing (%.6g left)", big, G.a[ci].tk, G.ppos[ci]);
        G.ppos[si] = -7.0003; G.pavg[si] = a->price;
        o.asset = si; o.side = SIDE_COVER; o.qty = 7; place_order(&o, err, 64);
        CHECK(G.ppos[si] == 0, "covering 7 of a 7.0003 short closes it (%.6g left)", G.ppos[si]);
    }
    {   /* big worlds: AI fund holdings, packed history, share codes */
        NewGameOpts bo = { 4321, 100000, MAX_STOCKS, MAX_COINS, MAX_BROKERS };
        world_new(&bo);
        for (int d = 0; d < 60 * HOURS_PER_DAY; d++) sim_tick();
        int ok = 1, most = 0, held = 0;
        for (int w = 1; w <= G.nbrokers; w++) {
            const Account *b = &G.acc[w];
            if (b->nhold > MAX_HOLD) ok = 0;
            if (b->nhold > most) most = b->nhold;
            int n = 0;
            for (int i = 0; i < MAX_ASSETS; i++) if ((G.held[i][(w - 1) >> 3] >> ((w - 1) & 7)) & 1) {
                n++;
                int s = hold_slot(w, i);
                if (s < 0 || b->h_q[s] == 0) ok = 0;
            }
            if (n != b->nhold) ok = 0;
            held += n;
        }
        CHECK(ok && held > 0, "fund holdings stay packed and indexed (%d held, at most %d in one fund)", held, most);
        int w = 1; Account *b = &G.acc[w];
        while (b->nhold) pos_put(w, b->h_ai[0], 0, 0);
        for (int i = 0; i < MAX_HOLD; i++) pos_put(w, i, 1 + i, 10);
        CHECK(b->nhold == MAX_HOLD && !pos_room(w, MAX_HOLD) && pos_room(w, 3), "a full fund has no room for a new asset, only the ones it holds");
        pos_put(w, MAX_HOLD, 5, 10);
        CHECK(pos_of(w, MAX_HOLD) == 0 && b->nhold == MAX_HOLD, "and a new position is not taken");
        pos_put(w, 4, 0, 0);
        CHECK(b->nhold == MAX_HOLD - 1 && pos_of(w, 4) == 0 && pos_of(w, MAX_HOLD - 1) == MAX_HOLD && pos_room(w, MAX_HOLD),
              "closing one frees a slot, the others keep their values");
        static uint8_t keep[sizeof G.held]; memcpy(keep, G.held, sizeof keep);
        acc_reindex(w);
        int same = !memcmp(keep, G.held, sizeof keep);
        CHECK(same, "rebuilding the index finds the same holdings");
        while (b->nhold) pos_put(w, b->h_ai[0], 0, 0);

        static Asset t; memset(&t, 0, sizeof t);
        t.vol = 0.3f; t.price = 50; bar_scale(&t); t.h_base = logf(50);
        float worst = 0;
        for (int i = 0; i < 200; i++) {   /* first 200 days, up 54x */
            float c = 50 * expf(0.02f * (float)i), o = c * 0.99f, h = c * 1.03f, l = c * 0.97f;   /* up 54x */
            bar_set(&t, i, o, h, l, c, 12345.0f);
            float e = fabsf(bar_close(&t, i) / c - 1);
            e = fmaxf(e, fabsf(bar_hi(&t, i) / h - 1)); e = fmaxf(e, fabsf(bar_lo(&t, i) / l - 1));
            if (e > worst) worst = e;
        }
        float first = bar_close(&t, 0), vv = bar_vol(&t, 5);
        CHECK(worst < 0.003f && fabsf(vv / 12345 - 1) < 0.07f, "6-byte bars keep prices within %.3f%% and volume within 7%% (%.0f)", worst * 100, vv);
        CHECK(fabsf(first / 50 - 1) < 0.01f, "older bars survive the scale moving with the price (%.2f)", first);
        static Asset c2; memset(&c2, 0, sizeof c2);
        c2.vol = 1.6f; bar_scale(&c2);
        CHECK(c2.h_k < t.h_k, "a wild coin gets a coarser scale than a stock (2^%d vs 2^%d)", c2.h_k, t.h_k);

        Custom cc, dd; char code[32];
        custom_default(&cc); cc.ns = MAX_STOCKS; cc.nc = MAX_COINS; cc.nb = MAX_BROKERS;
        share_encode(&cc, code, sizeof code);
        CHECK(share_decode(code, &dd) && dd.ns == MAX_STOCKS && dd.nc == MAX_COINS && dd.nb == MAX_BROKERS,
              "share codes carry the biggest worlds: %s", code);
        custom_builtin(0, &cc);
        CHECK(share_decode("AA87W-XASSF-FDAAC-ABSD2-G8B", &dd) && dd.seed == cc.seed && dd.ns == cc.ns && dd.nc == cc.nc && dd.nb == cc.nb,
              "an older 23-letter share code still works");
        int dupn = 0;
        for (int i = 1; i <= G.nbrokers; i++) for (int j = i + 1; j <= G.nbrokers; j++) if (!strcmp(G.acc[i].name, G.acc[j].name)) dupn++;
        int dupc = 0;
        for (int i = 0; i < G.nassets; i++) for (int j = i + 1; j < G.nassets; j++) if (!strcmp(G.a[i].name, G.a[j].name)) dupc++;
        for (int i = 0; i < G.nassets; i++) for (int j = i + 1; j < G.nassets; j++) if (!strcmp(G.a[i].name, G.a[j].name)) printf("   dup asset %d %d %s\n", i, j, G.a[i].name);
        for (int i = 1; i <= G.nbrokers; i++) for (int j = i + 1; j <= G.nbrokers; j++) if (!strcmp(G.acc[i].name, G.acc[j].name)) printf("   dup fund %s\n", G.acc[i].name);
        CHECK(!dupn && !dupc, "%d funds and %d assets all have their own names", G.nbrokers, G.nassets);
    }
    /* ---- banks ---- */
    {
        new_world(7, 24);
        for (int i = 0; i < G.nassets; i++) G.ppos[i] = 0;
        G.acc[0].cash = 100000; G.nomargin = 0;
        int tied = 1;
        for (int b = 0; b < NBANKS; b++) tied &= G.bk_kind[b] == 0 || G.bk_ai[b] == 255 || bank_can_tie(G.bk_ai[b]);
        CHECK(G.bk_ready && tied, "three banks, each tied to a finance stock or ETF: %s / %s / %s", bank_name(0), bank_name(1), bank_name(2));
        CHECK(bank_dep_rate(0) != bank_dep_rate(1) || bank_dep_rate(1) != bank_dep_rate(2), "the banks offer different rates (%.2f %.2f %.2f)",
              bank_dep_rate(0) * 100, bank_dep_rate(1) * 100, bank_dep_rate(2) * 100);
        double e0 = equity_of(0);
        CHECK(bank_deposit(1, 40000) && fabs(G.acc[0].cash - 60000) < 0.01 && fabs(equity_of(0) - e0) < 0.01, "a deposit moves cash, equity unchanged");
        CHECK(!bank_deposit(1, 1e9), "deposit over free cash is refused: %s", EV.msg);
        int d0 = G.day;
        while (G.day < d0 + 10) sim_tick();
        CHECK(G.bk_dep[1] > 40000 && G.bk_earned[1] > 0, "a deposit earns interest daily (+%.2f)", G.bk_earned[1]);
        double c0 = G.acc[0].cash, w = bank_withdraw(1, 1e18);
        CHECK(w > 40000 && G.bk_dep[1] == 0 && fabs(G.acc[0].cash - c0 - w) < 0.01, "withdraw all, any time, no fee");
        G.credit = CR_A; double room = borrow_room();
        CHECK(room > 0 && bank_borrow(0, room * 0.5) && G.bk_line[0] > 0, "borrow on a credit line (room %.0f)", room);
        CHECK(!bank_borrow(2, room * 10), "borrowing over the limit is refused, across banks");
        double L = G.bk_line[0]; d0 = G.day;
        while (G.day < d0 + 5) sim_tick();
        CHECK(G.bk_line[0] > L, "the line accrues interest (%.2f)", G.bk_line[0] - L);
        CHECK(bank_repay(-1, 1e18) > 0 && bank_debt() == 0, "repay all clears it");
        G.credit = CR_CCC;
        CHECK(!bank_borrow(0, 1000), "CCC can't borrow");
        G.credit = CR_A; bank_borrow(0, borrow_room() * 0.9);
        G.acc[0].cash -= equity_of(0) * 0.9;
        bank_check();
        CHECK(bank_debt() <= equity_of(0) + 1 && G.loan_calls > 0, "loan margin call pays debt down (debt %.0f eq %.0f)", bank_debt(), equity_of(0));
        /* term loans */
        G.acc[0].cash = 1e6; G.credit = CR_A; G.m.rate = 0.04f; G.m.y2 = 0.042f; G.m.y10 = 0.045f; memset(G.bk_dep_fix, 0, sizeof G.bk_dep_fix);
        CHECK(bank_term_rate(0, 360) > bank_term_rate(0, 12), "loan rates rise with the term (1y %.2f%% 30y %.2f%%)", bank_term_rate(0, 12) * 100, bank_term_rate(0, 360) * 100);
        int t = bank_borrow_term(2, 50000, 60, TP_END);
        CHECK(t >= 0 && G.tl_bank[t] == 2 && bank_debt_at(2) >= 50000, "a 5-year term loan at bank 3");
        double tl0 = G.tl_amt[t]; d0 = G.day;
        while (G.day < d0 + 3) sim_tick();
        CHECK(G.tl_amt[t] > tl0, "a term loan accrues interest (%.2f)", G.tl_amt[t] - tl0);
        G.tl_start[t] = (int16_t)(G.day - G.tl_days[t] + 1);
        d0 = G.day; while (G.day < d0 + 1) sim_tick();
        CHECK(G.tl_amt[t] == 0, "a term loan is repaid from cash when it ends");
        t = bank_borrow_term(0, 12000, 12, TP_MONTH);
        double p1 = tloan_payment(t);
        CHECK(t >= 0 && p1 > 1000 && p1 < 1100, "a 12-month loan pays about 1/12 a month (%.2f)", p1);
        d0 = G.day; while (G.day < d0 + 12 * DAYS_PER_MONTH + 1) sim_tick();
        CHECK(G.tl_amt[t] == 0 && bank_debt() < 1, "after 12 payments the loan is gone");
        /* a bank whose stock goes bankrupt fails */
        int fb = -1;
        for (int b = 0; b < NBANKS; b++) if (G.bk_kind[b] == BK_STOCK) fb = b;
        if (fb >= 0) {
            G.bk_dep[fb] = 300000; G.bk_line[fb] = 5000; c0 = G.acc[0].cash;
            G.a[G.bk_ai[fb]].delisted = 1;
            d0 = G.day; while (G.day < d0 + 1) sim_tick();
            CHECK(G.bk_dep[fb] == 0 && G.acc[0].cash > c0 + 270000 && G.acc[0].cash < c0 + 280000 && G.bk_line[fb] >= 5000,
                  "a failed bank: $250k insured, half the rest back, the debt stays (%.0f back)", G.acc[0].cash - c0);
            G.bk_line[fb] = 0;
        } else CHECK(1, "(no listed bank in this world to fail)");
        /* save and load */
        G.bk_dep[2] = 777; G.bk_line[1] = 1234; G.credit = CR_BB;
        save_game(3); G.bk_dep[2] = 0; G.bk_line[1] = 0; G.credit = 0;
        load_game(3);
        CHECK(fabs(G.bk_line[1] - 1234) < 0.01 && G.credit == CR_BB && G.bk_dep[2] >= 777, "the banks survive save and load");
        /* an older save: term deposits and the loan move to bank 1 */
        G.bk_ready = 0; memset(G.bk_dep, 0, sizeof G.bk_dep); memset(G.bk_line, 0, sizeof G.bk_line);
        G.dep_amt[0] = 1000; G.dep_rate[0] = 0.05f; G.dep_start[0] = (int16_t)G.day; G.dep_days[0] = 63; G.loan = 500;
        bank_setup(0);
        CHECK(G.bk_dep[0] >= 1000 && G.bk_line[0] == 500 && G.dep_amt[0] == 0 && G.loan == 0, "an older save's deposits and loan move to bank 1");
        /* commands */
        G.bk_line[0] = 0; G.acc[0].cash = 1e6; U.ksel = 0;
        run_command("deposit 5k 2");
        CHECK(fabs(G.bk_dep[1] - 5000) < 0.01, "deposit 5k 2: $5,000 into bank 2");
        run_command("withdraw all 2");
        CHECK(G.bk_dep[1] == 0, "withdraw all 2");
        run_command("borrow 20k 5y monthly @3");
        int found = 0; for (int k = 0; k < MAX_TLOANS; k++) if (G.tl_amt[k] > 0 && G.tl_bank[k] == 2 && G.tl_pay[k] == TP_MONTH) found = 1;
        CHECK(found, "borrow 20k 5y monthly @3");
        run_command("repay all");
        CHECK(bank_debt() < 0.01, "repay all");
        /* admin commands, now with a / */
        run_command("/bankreset");
        CHECK(bank_debt() == 0 && bank_deposits() == 0 && credit_grade() == CR_A, "/bankreset");
        c0 = G.acc[0].cash;
        run_command("/deposit 5000 3");
        CHECK(fabs(G.acc[0].cash - c0) < 0.01 && G.bk_dep[2] == 5000, "/deposit adds money without spending cash");
        run_command("/bank 2 rate dep 9");
        CHECK(fabs(bank_dep_rate(1) - 0.09f) < 1e-6, "/bank 2 rate dep 9 fixes its deposit rate");
        run_command("/bank 2 rate dep market");
        CHECK(G.bk_dep_fix[1] == 0, "/bank 2 rate dep market");
        G.nomargin = 1;
        run_command("/tloan 1e9 30y monthly 1");
        CHECK(G.tl_amt[0] == 1e9 && G.tl_pay[0] == TP_MONTH && G.tl_bank[0] == 0, "/tloan ignores the limit");
        run_command("/freeloans");
        double f0 = G.tl_amt[0]; d0 = G.day; while (G.day < d0 + 2) sim_tick();
        CHECK(G.bank_free && G.tl_amt[0] == f0, "/freeloans stops interest");
        run_command("/loan 2000 2");
        CHECK(G.bk_line[1] == 2000, "/loan 2000 2 sets bank 2's line");
        run_command("/forgive lines");
        CHECK(G.bk_line[1] == 0 && G.tl_amt[0] > 0, "/forgive lines leaves term loans");
        run_command("/forgive 1");
        CHECK(bank_debt() == 0, "/forgive 1 writes off a term loan");
        G.nomargin = 0; G.bank_free = 0;
        run_command("/loan 50000"); G.acc[0].cash -= 50000; int calls = G.loan_calls;
        run_command("/loancall");
        CHECK(G.loan_calls == calls + 1, "/loancall makes a call");
        G.bk_dep[0] = 10; run_command("/bank 1 fail");
        CHECK(G.bk_dep[0] == 0, "/bank 1 fail");
        run_command("/cash 2.5k");
        run_command("admin cash 5");   /* the old way only explains the new one */
        run_command("/bankreset");
    }
    {   /* F10 admin menu: You & funds > /cash, type an amount, Enter */
        U.have_game = 1; U.screen = SCR_MARKET; U.cmd_on = U.t_on = 0;
        double c0 = G.acc[0].cash;
        const int seq[] = { K_F10, K_RIGHT, K_RIGHT, K_ENTER, '7', '5', '0', K_ENTER };
        for (unsigned i = 0; i < sizeof seq / sizeof *seq; i++) { push_key(seq[i]); ui_frame(); if (!i) CHECK(U.screen == SCR_ADMIN, "F10 opens the admin menu"); }
        CHECK(fabs(G.acc[0].cash - c0 - 750) < 0.01, "admin menu runs /cash 750");
        CHECK(U.screen == SCR_ADMIN, "digits typed in a value don't switch hubs");
        push_key('y'); ui_frame(); push_key(K_ESC); ui_frame();
        CHECK(U.screen == SCR_ADMIN, "Esc leaves the values first");
        push_key('y'); ui_frame(); CHECK(U.screen == SCR_ADMIN, "a letter jumps, not a key");
        push_key(K_ESC); ui_frame();
        CHECK(U.screen == SCR_MARKET, "Esc backs out of the admin menu");
        push_key(K_F1); ui_frame(); CHECK(U.screen == SCR_HELP && !U.hlist && U.hpage == 1, "F1 opens this screen's topic");
        push_key(K_ESC); ui_frame(); CHECK(U.hlist, "Esc lists the topics");
        push_key(K_DOWN); ui_frame(); push_key(K_ENTER); ui_frame();
        CHECK(!U.hlist && U.hpage == 2, "Enter reads a topic");
        push_key(K_F1); ui_frame(); CHECK(U.screen == SCR_MARKET, "F1 again closes help");
    }
    {   /* options: digits switch hubs until Enter starts a quantity */
        int st = -1;
        for (int i = 0; i < G.nassets; i++) if (is_stock(&G.a[i]) && !G.a[i].delisted) { st = i; break; }
        U.cur = st; U.screen = SCR_OPTIONS; U.op_qty = 1; U.op_entry = 0; U.cmd_on = U.t_on = 0;
        push_key('7'); ui_frame(); CHECK(U.screen == SCR_BANK && U.op_qty == 1, "7 on Options goes to the Bank");
        U.screen = SCR_OPTIONS;
        push_key(K_ENTER); ui_frame(); push_key('3'); ui_frame();
        CHECK(U.screen == SCR_OPTIONS && U.op_entry && U.op_qty == 3, "Enter, then digits type contracts");
        push_key(K_ESC); ui_frame(); CHECK(U.screen == SCR_OPTIONS && !U.op_entry, "Esc cancels the entry");
    }
    settings_defaults(); settings_save(); settings_apply();

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

int main(int argc, char **argv) {
    const char *dir = getenv("PICOMARKET_SD");
    if (dir) sd_root = dir;
    if (getenv("PICOMARKET_NOSD")) no_sd = 1;
    settings_load();
    settings_apply();
    if (argc > 2 && !strcmp(argv[1], "--stats")) return stats_main(atoi(argv[2]));
    if (argc > 1 && !strcmp(argv[1], "--orderpeak")) return order_peak();
    if (argc > 1 && !strcmp(argv[1], "--selftest")) return selftest();
    if (argc > 2 && !strcmp(argv[1], "--script")) return run_script(argv[2]);
    if (argc > 2 && !strcmp(argv[1], "--bench")) {
        new_world(argc > 4 ? atoi(argv[4]) : 1, 24);
        int d = atoi(argv[2]);
        clock_t c0 = clock();
        for (int i = 0; i < d * HOURS_PER_DAY; i++) sim_tick();
        printf("%d days: %.3fs, equity of top broker etc.\n", d, (double)(clock() - c0) / CLOCKS_PER_SEC);
        return 0;
    }
    printf("usage: %s --selftest | --script FILE | --bench DAYS [--seed N]\n", argv[0]);
    return 1;
}

/* --stats DAYS: how the market behaves, for tuning (not a test) */
int stats_main(int days) {
    NewGameOpts o = { 3, 100000, 40, 16, 24 };
    world_new(&o);
    static float r[MAX_ASSETS][3000];
    int inv_days = 0, inv_before_contr = 0, phase_prev = G.m.phase, last_inv = -9999;
    int depeg = 0, unlocks = 0, halv = 0, burns = 0;
    float y2min = 1, y2max = 0, y10min = 1, y10max = 0, hymin = 1, hymax = 0;
    if (days > 3000) days = 3000;
    for (int d = 0; d < days; d++) {
        float p0[MAX_ASSETS]; for (int i = 0; i < G.nassets; i++) p0[i] = G.a[i].delisted ? 0 : G.a[i].price * (float)G.a[i].split_factor;
        int nh = G.news_head;
        for (int h = 0; h < HOURS_PER_DAY; h++) sim_tick();
        for (int i = 0; i < G.nassets; i++) r[i][d] = (p0[i] > 0 && G.a[i].price > 0 && !G.a[i].delisted) ? logf(G.a[i].price * (float)G.a[i].split_factor / p0[i]) : 0;
        for (int k = nh; k != G.news_head; k = (k + 1) % MAX_NEWS) {
            const char *t = G.news[k].text;
            if (strstr(t, "peg to") || strstr(t, "BREAKS")) depeg++;
            if (strstr(t, "token unlock")) unlocks++;
            if (strstr(t, "halving")) halv++;
            if (strstr(t, "burns")) burns++;
        }
        if (G.m.inverted) { inv_days++; last_inv = d; }
        if (G.m.phase == PH_CONTRACTION && phase_prev != PH_CONTRACTION && d - last_inv < 250) inv_before_contr++;
        phase_prev = G.m.phase;
        y2min = fminf(y2min, G.m.y2); y2max = fmaxf(y2max, G.m.y2);
        y10min = fminf(y10min, G.m.y10); y10max = fmaxf(y10max, G.m.y10);
        hymin = fminf(hymin, G.m.hy); hymax = fmaxf(hymax, G.m.hy);
        if (d % 250 == 0) printf("day %4d %-12s rate %.2f%% 2y %.2f%% 10y %.2f%% hy %.2f%% hm %.2f | GOV2 %.2f GOV10 %.2f HYLD %.2f PUSD %.3f\n", d,
            phase_name(G.m.phase), G.m.rate * 100, G.m.y2 * 100, G.m.y10 * 100, G.m.hy * 100, G.m.hm,
            G.a[G.nassets - 3].price, G.a[G.nassets - 2].price, G.a[G.nassets - 1].price, G.a[G.nstocks].price);
    }
    printf("yields: 2y %.2f..%.2f  10y %.2f..%.2f  hy %.2f..%.2f; inverted %d of %d days; contractions after an inversion: %d\n",
           y2min * 100, y2max * 100, y10min * 100, y10max * 100, hymin * 100, hymax * 100, inv_days, days, inv_before_contr);
    printf("crypto: %d depegs, %d unlocks, %d halvings, %d burns\n", depeg, unlocks, halv, burns);
    /* stylised facts over stocks */
    double ac1 = 0, ac2 = 0, kurt = 0, same = 0, diff = 0; int na = 0, ns = 0, nd = 0;
    for (int i = 0; i < G.nstocks; i++) {
        double m = 0, v = 0, c1 = 0, c2 = 0, k4 = 0;
        for (int d = 0; d < days; d++) m += r[i][d];
        m /= days;
        for (int d = 0; d < days; d++) { double x = r[i][d] - m; v += x * x; k4 += x * x * x * x; }
        v /= days; k4 /= days;
        double v2m = v, v2v = 0;
        for (int d = 1; d < days; d++) {
            double x = r[i][d] - m, y = r[i][d - 1] - m;
            c1 += x * y;
            c2 += (x * x - v2m) * (y * y - v2m);
        }
        for (int d = 0; d < days; d++) { double x = r[i][d] - m; v2v += (x * x - v2m) * (x * x - v2m); }
        ac1 += c1 / days / v; ac2 += c2 / v2v; kurt += k4 / (v * v); na++;
        for (int j = i + 1; j < G.nstocks; j++) {
            double sxy = 0, sxx = 0, syy = 0;
            for (int d = 0; d < days; d++) { sxy += r[i][d] * r[j][d]; sxx += r[i][d] * r[i][d]; syy += r[j][d] * r[j][d]; }
            double c = sxy / sqrt(sxx * syy);
            if (G.a[i].sector == G.a[j].sector) { same += c; ns++; } else { diff += c; nd++; }
        }
    }
    printf("stocks: return autocorr %.3f, squared-return autocorr %.3f (streaks), kurtosis %.1f (3 = normal)\n", ac1 / na, ac2 / na, kurt / na);
    printf("correlation: same sector %.2f, different sectors %.2f\n", same / ns, diff / nd);
    /* the market as a whole: equal-weight average of stock returns */
    {
        static double ix[3000]; double m = 0, v = 0, k4 = 0, c2 = 0, vv = 0;
        for (int d = 0; d < days; d++) { ix[d] = 0; for (int i = 0; i < G.nstocks; i++) ix[d] += r[i][d]; ix[d] /= G.nstocks; m += ix[d]; }
        m /= days;
        for (int d = 0; d < days; d++) { double x = ix[d] - m; v += x * x; k4 += x * x * x * x; }
        v /= days; k4 /= days;
        for (int d = 0; d < days; d++) { double x = ix[d] - m; vv += (x * x - v) * (x * x - v); }
        for (int d = 1; d < days; d++) { double x = ix[d] - m, y = ix[d - 1] - m; c2 += (x * x - v) * (y * y - v); }
        printf("market: annual vol %.1f%%, kurtosis %.1f, squared-return autocorr %.3f\n", sqrt(v * DAYS_PER_YEAR) * 100, k4 / (v * v), c2 / vv);
    }
    return 0;
}
