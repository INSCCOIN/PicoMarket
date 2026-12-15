/* Desktop harness: runs the exact game code headless for tests, benchmarks
 * and scripted screenshots.
 *   picomarket_host --selftest
 *   picomarket_host --bench DAYS [--seed N]
 *   picomarket_host --script FILE      (see tools/shots.txt)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "../../src/ui.h"

static uint32_t vclock = 1000;
static uint8_t rgb[SCR_H][SCR_W][3];
static int keyq[256], kh, kt;
static const char *save_dir = "saves";

uint32_t plat_ms(void) { return vclock; }
int plat_key(void) { if (kh == kt) return -1; int k = keyq[kh]; kh = (kh + 1) & 255; return k; }
static void push_key(int k) { keyq[kt] = k; kt = (kt + 1) & 255; }
void plat_lcd_row(int y, const uint8_t *row4) {
    for (int x = 0; x < SCR_W; x++) {
        int c = (x & 1) ? (row4[x >> 1] & 15) : (row4[x >> 1] >> 4);
        uint32_t p = PALETTE[c];
        rgb[y][x][0] = p >> 16; rgb[y][x][1] = p >> 8; rgb[y][x][2] = p;
    }
}
void plat_lcd_done(void) {}
int plat_battery(void) { return -1; }
void plat_idle(void) {}
int plat_store_slots(void) { return 4; }

static void slot_path(char *b, int slot) { snprintf(b, 256, "%s/slot%d.bin", save_dir, slot); }
int plat_store_write(int slot, const void *data, uint32_t len) {
    char p[256]; slot_path(p, slot);
    FILE *f = fopen(p, "wb"); if (!f) return -1;
    size_t n = fwrite(data, 1, len, f); fclose(f);
    return n == len ? 1 : -1;
}
int plat_store_read(int slot, void *data, uint32_t len) {
    char p[256]; slot_path(p, slot);
    FILE *f = fopen(p, "rb"); if (!f) return 0;
    size_t n = fread(data, 1, len, f); fclose(f);
    return n == len ? 1 : 0;
}

static void shot(const char *fn) {
    gfx_flush(1);
    FILE *f = fopen(fn, "wb");
    if (!f) { perror(fn); return; }
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    fwrite(rgb, 1, sizeof rgb, f);
    fclose(f);
}

static int keyname(const char *s) {
    static const struct { const char *n; int k; } T[] = {
        {"up",K_UP},{"down",K_DOWN},{"left",K_LEFT},{"right",K_RIGHT},{"enter",K_ENTER},{"esc",K_ESC},
        {"bs",K_BS},{"tab",K_TAB},{"del",K_DEL},{"pgup",K_PGUP},{"pgdn",K_PGDN},{"space",' '},
        {"f1",K_F1},{"f5",K_F5},{"home",K_HOME},{"end",K_END} };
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
        else if (!strcmp(line, "text")) { for (char *c = arg; *c; c++) { push_key((unsigned char)*c); ui_frame(); } }
        else if (!strcmp(line, "wait")) run_frames(atoi(arg));
        else if (!strcmp(line, "ticks")) { int n = atoi(arg); for (int i = 0; i < n; i++) sim_tick(); EV.flags = 0; U.dirty = 1; ui_frame(); }
        else if (!strcmp(line, "shot")) { ui_frame(); shot(arg); printf("wrote %s\n", arg); }
        else if (!strcmp(line, "print")) printf("day %d hour %d eq %.2f cash %.2f msg '%s'\n", G.day, G.hour, equity_of(0), G.acc[0].cash, U.msg);
    }
    fclose(f);
    return 0;
}

/* ---------------- self tests ---------------- */
static int fails;
#define CHECK(c, ...) do { if (c) { printf("  ok   "); } else { printf("  FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

static double total_units(int ai) {
    double s = G.a[ai].mm_inv + G.a[ai].retail_pos;
    for (int w = 0; w <= G.nbrokers; w++) s += G.acc[w].pos[ai];
    return s;
}

static void new_world(uint32_t seed, int nb) {
    NewGameOpts o = { seed, 100000, 24, 10, nb };
    world_new(&o);
}

static int selftest(void) {
    printf("PicoMarket self-test, Game struct = %zu bytes\n", sizeof(Game));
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
    CHECK(place_order(&o, err, 64) && G.acc[0].pos[ai] == 100, "market buy fills: %s", err);
    o.side = SIDE_SELL; o.qty = 500;
    place_order(&o, err, 64);
    CHECK(G.acc[0].pos[ai] == 0, "sell more than held is clipped to the position (%s)", err);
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
    CHECK(!find_order(id) && G.acc[0].pos[ai] == 50, "limit fills when the ask trades through (pos %.0f)", G.acc[0].pos[ai]);

    /* stop fires */
    Order s = {0}; s.owner = 0; s.asset = ai; s.side = SIDE_SELL; s.type = OT_STOP; s.qty = 50; s.gtc = 1;
    s.stop = a->price * 0.97f;
    id = place_order(&s, err, 64);
    EV.flags = 0;
    a->mid *= 0.95f; a->price = a->mid;
    process_orders();
    CHECK(G.acc[0].pos[ai] == 0 && (EV.flags & EV_PAUSE), "stop fires and asks the UI to pause: %s", EV.msg);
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
    CHECK(!find_order(id) && G.acc[0].pos[ai] == 0, "trailing stop fires on the way down");
    EV.flags = 0;

    /* bracket */
    Order br = {0}; br.owner = 0; br.asset = ai; br.side = SIDE_BUY; br.type = OT_MARKET; br.qty = 30;
    br.sl = a->price * 0.9f; br.tp = a->price * 1.1f;
    place_order(&br, err, 64);
    int legs = 0; for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].owner == 0 && G.ord[i].oco) legs++;
    CHECK(legs == 2, "bracket places linked stop-loss and take-profit (%d legs)", legs);
    a->mid = a->price = a->price * 1.15f; process_orders();
    legs = 0; for (int i = 0; i < MAX_ORDERS; i++) if (G.ord[i].active && G.ord[i].owner == 0) legs++;
    CHECK(G.acc[0].pos[ai] == 0 && legs == 0, "take-profit fills and cancels the stop-loss");

    /* short + margin call */
    G.acc[0].cash = 20000;
    float px = a->price;
    Order sh = {0}; sh.owner = 0; sh.asset = ai; sh.side = SIDE_SHORT; sh.type = OT_MARKET; sh.qty = lot_round(a, 30000 / px);
    place_order(&sh, err, 64);
    CHECK(G.acc[0].pos[ai] < 0, "short opens: %s", err);
    a->mid = a->price = px * 1.6f;
    EV.flags = 0;
    margin_check(0);
    CHECK(G.acc[0].pos[ai] == 0 || equity_of(0) >= 0.3 * short_value(0), "margin call buys in the short: %s", EV.msg);
    EV.flags = 0;

    /* TWAP */
    G.acc[0].cash = 1e7;
    Order tw = {0}; tw.owner = 0; tw.asset = ai; tw.side = SIDE_BUY; tw.type = OT_TWAP; tw.qty = 700; tw.twap_n = 7;
    id = place_order(&tw, err, 64);
    for (int i = 0; i < 7; i++) process_orders();
    CHECK(!find_order(id) && fabs(G.acc[0].pos[ai] - 700) < 1, "TWAP works the order over 7 slices (pos %.0f)", G.acc[0].pos[ai]);

    /* crypto fractional */
    int ci = G.nstocks + 3;
    Order cb = {0}; cb.owner = 0; cb.asset = ci; cb.side = SIDE_BUY; cb.type = OT_MARKET; cb.qty = 0.5f;
    if (G.a[ci].price > 1000) { place_order(&cb, err, 64); CHECK(G.acc[0].pos[ci] > 0.49f, "fractional crypto buy: %s", err); }
    else { cb.qty = 1000.25f; place_order(&cb, err, 64); CHECK(G.acc[0].pos[ci] > 0, "crypto buy: %s", err); }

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
        if (!isfinite(G.a[i].price) || G.a[i].price <= 0) finite = 0;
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
            float c1 = x->h_close[(G.hist_pos - n + k - 1 + HIST * 2) % HIST];
            float c2 = x->h_close[(G.hist_pos - n + k + HIST * 2) % HIST];
            double r = log(c2 / c1); s += r; s2 += r * r; m++;
        }
        double sd = sqrt(s2 / m - (s / m) * (s / m)) * sqrt(DAYS_PER_YEAR);
        if (!x->stable && (sd > x->vol * 2.2 || sd < x->vol * 0.4)) bad++;
        if (i % 4 == 0) printf("  %-5s %10.4f %10.4f   %5.2f      %5.2f\n", x->tk, x->price, x->fair, x->vol, sd);
    }
    CHECK(bad <= G.nassets / 6, "realized volatility near targets (%d outliers)", bad);
    printf("  stock index %.1f, crypto index %.1f, phase %s, rate %.2f%%\n",
           G.idx_hist[(G.hist_pos - 1 + HIST) % HIST], G.cidx_hist[(G.hist_pos - 1 + HIST) % HIST], phase_name(G.m.phase), G.m.rate * 100);
    int active = 0; for (int w = 1; w <= G.nbrokers; w++) if (G.acc[w].trades) active++;
    CHECK(active >= G.nbrokers * 2 / 3, "%d/%d brokers trading", active, G.nbrokers);

    /* save / load round trip */
    int32_t day = G.day;
    CHECK(save_game(3) > 0, "save to slot 3");
    uint32_t sum = game_checksum();
    sim_tick();
    CHECK(load_game(3) > 0 && G.day == day && game_checksum() == sum, "load restores the exact state");
    /* determinism */
    new_world(99, 16); for (int i = 0; i < 700; i++) sim_tick(); uint32_t h1 = game_checksum();
    new_world(99, 16); for (int i = 0; i < 700; i++) sim_tick(); uint32_t h2 = game_checksum();
    CHECK(h1 == h2, "same seed gives the same world and history");

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}

int main(int argc, char **argv) {
    const char *dir = getenv("PICOMARKET_SAVES");
    if (dir) save_dir = dir;
    char cmd[300]; snprintf(cmd, sizeof cmd, "mkdir -p %s", save_dir); if (system(cmd)) {}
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
