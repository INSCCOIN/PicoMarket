/* PicoMarket for Linux: draws to the framebuffer (/dev/fb0), reads the keyboard
 * from the terminal it was started in. Made for 480x320 screens: the game's
 * 320x320 picture sits in the middle with a margin either side; it centres on
 * any other size too.
 *   ./picomarket                  run on /dev/fb0
 *   PICOMARKET_FB=/dev/fb1 ./picomarket
 * Saves go to a PicoMarket/ folder next to the program (PICOMARKET_DIR
 * overrides). Ctrl-Q quits (Ctrl-C too). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <dirent.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include "../../src/ui.h"

/* ---------- time ---------- */
uint32_t plat_ms(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
}
void plat_idle(void) { usleep(4000); }

/* ---------- the screen ---------- */
static int fb_fd = -1, fb_w, fb_h, fb_bpp, fb_stride, off_x, off_y;
static uint8_t *fb;
static size_t fb_len;
static int fb_r, fb_g, fb_b, fb_rl, fb_gl, fb_bl;   /* bit offsets and lengths */

static uint32_t pack(uint32_t rgb) {
    uint32_t r = rgb >> 16 & 255, g = rgb >> 8 & 255, b = rgb & 255;
    return (r >> (8 - fb_rl)) << fb_r | (g >> (8 - fb_gl)) << fb_g | (b >> (8 - fb_bl)) << fb_b;
}
static void put(uint8_t *p, uint32_t v) {
    if (fb_bpp == 32) memcpy(p, &v, 4);
    else if (fb_bpp == 24) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; }
    else { uint16_t s = (uint16_t)v; memcpy(p, &s, 2); }
}
static void fill_all(uint32_t rgb) {   /* the margins, in the theme's background */
    if (!fb) return;
    uint32_t v = pack(rgb); int bp = fb_bpp / 8;
    for (int y = 0; y < fb_h; y++) for (int x = 0; x < fb_w; x++) put(fb + y * fb_stride + x * bp, v);
}
void plat_lcd_row(int y, const uint8_t *row4) {
    if (!fb || y + off_y < 0 || y + off_y >= fb_h) return;
    uint32_t pal[16]; for (int i = 0; i < 16; i++) pal[i] = pack(PALETTE[i]);
    int bp = fb_bpp / 8;
    uint8_t *line = fb + (size_t)(y + off_y) * fb_stride;
    for (int x = 0; x < SCR_W; x++) {
        int px = x + off_x;
        if (px < 0 || px >= fb_w) continue;
        int c = (x & 1) ? (row4[x >> 1] & 15) : (row4[x >> 1] >> 4);
        put(line + px * bp, pal[c]);
    }
}
void plat_lcd_done(void) { if (fb && fb_fd < 0) msync(fb, fb_len, MS_ASYNC); }
void plat_palette_changed(void) { fill_all(PALETTE[0]); gfx_invalidate(); }

static int tty_graphics;
static int fb_open(void) {
    const char *dev = getenv("PICOMARKET_FB"); if (!dev) dev = "/dev/fb0";
    const char *test = getenv("PICOMARKET_FB_FILE");   /* a plain file standing in for a 480x320x32 screen */
    if (test) {
        fb_w = 480; fb_h = 320; fb_bpp = 32; fb_stride = fb_w * 4; fb_len = (size_t)fb_stride * fb_h;
        fb_r = 16; fb_g = 8; fb_b = 0; fb_rl = fb_gl = fb_bl = 8;
        int f = open(test, O_RDWR | O_CREAT, 0644);
        if (f < 0 || ftruncate(f, (off_t)fb_len)) { perror(test); return 0; }
        fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
        close(f);
    } else {
        fb_fd = open(dev, O_RDWR);
        if (fb_fd < 0) { fprintf(stderr, "picomarket: can't open %s: %s\n", dev, strerror(errno)); return 0; }
        struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
        if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) || ioctl(fb_fd, FBIOGET_FSCREENINFO, &f)) { perror("framebuffer info"); return 0; }
        fb_w = (int)v.xres; fb_h = (int)v.yres; fb_bpp = (int)v.bits_per_pixel; fb_stride = (int)f.line_length;
        if (fb_bpp != 16 && fb_bpp != 24 && fb_bpp != 32) { fprintf(stderr, "picomarket: %d-bit framebuffer not supported\n", fb_bpp); return 0; }
        fb_r = v.red.offset; fb_g = v.green.offset; fb_b = v.blue.offset;
        fb_rl = v.red.length; fb_gl = v.green.length; fb_bl = v.blue.length;
        fb_len = (size_t)fb_stride * fb_h;
        fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, (off_t)v.yoffset * fb_stride);
    }
    if (fb == MAP_FAILED) { fb = NULL; perror("mmap"); return 0; }
    off_x = (fb_w - SCR_W) / 2; off_y = (fb_h - SCR_H) / 2;
    if (off_y < 0) off_y = 0;   /* a short screen: the top stays (header first) */
    /* the console's text cursor and messages stay off the picture */
    if (!test && ioctl(STDIN_FILENO, KDSETMODE, KD_GRAPHICS) == 0) tty_graphics = 1;
    return 1;
}

/* ---------- the keyboard: the terminal, raw ---------- */
static struct termios tio_old;
static int tio_set;
static void restore(void) {
    if (tio_set) { tcsetattr(STDIN_FILENO, TCSANOW, &tio_old); tio_set = 0; }
    if (tty_graphics) { ioctl(STDIN_FILENO, KDSETMODE, KD_TEXT); tty_graphics = 0; }
    printf("\033[?25h"); fflush(stdout);
}
static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }
static void kbd_open(void) {
    if (tcgetattr(STDIN_FILENO, &tio_old) == 0) {
        struct termios t = tio_old;
        t.c_lflag &= ~(ICANON | ECHO | ISIG);
        t.c_iflag &= ~(IXON | ICRNL | INLCR);
        t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &t); tio_set = 1;
    }
    fcntl(STDIN_FILENO, F_SETFL, fcntl(STDIN_FILENO, F_GETFL) | O_NONBLOCK);
    printf("\033[?25l"); fflush(stdout);
}

static unsigned char ib[64]; static int in_n;
static void fill(void) {
    if (in_n < (int)sizeof ib) { ssize_t r = read(STDIN_FILENO, ib + in_n, sizeof ib - in_n); if (r > 0) in_n += (int)r; }
}
static void eat(int n) { memmove(ib, ib + n, in_n - n); in_n -= n; }
/* escape sequences from xterm-style terminals and the Linux console */
static const struct { const char *s; int k; } SEQ[] = {
    { "[A", K_UP }, { "[B", K_DOWN }, { "[C", K_RIGHT }, { "[D", K_LEFT },
    { "OA", K_UP }, { "OB", K_DOWN }, { "OC", K_RIGHT }, { "OD", K_LEFT },
    { "[H", K_HOME }, { "[F", K_END }, { "OH", K_HOME }, { "OF", K_END },
    { "[1~", K_HOME }, { "[4~", K_END }, { "[3~", K_DEL }, { "[5~", K_PGUP }, { "[6~", K_PGDN },
    { "OP", K_F1 }, { "OQ", K_F2 }, { "OR", K_F3 }, { "OS", K_F4 },
    { "[[A", K_F1 }, { "[[B", K_F2 }, { "[[C", K_F3 }, { "[[D", K_F4 }, { "[[E", K_F5 },
    { "[11~", K_F1 }, { "[12~", K_F2 }, { "[13~", K_F3 }, { "[14~", K_F4 }, { "[15~", K_F5 },
    { "[17~", K_F6 }, { "[18~", K_F7 }, { "[19~", K_F8 }, { "[20~", K_F9 }, { "[21~", K_F10 },
};
int plat_key(void) {
    fill();
    if (!in_n) return -1;
    int c = ib[0];
    if (c == 27) {
        if (in_n == 1) { usleep(15000); fill(); }   /* a lone Esc, or the start of a sequence */
        if (in_n == 1) { eat(1); return K_ESC; }
        for (unsigned i = 0; i < sizeof SEQ / sizeof *SEQ; i++) {
            int l = (int)strlen(SEQ[i].s);
            if (in_n >= 1 + l && !memcmp(ib + 1, SEQ[i].s, l)) { eat(1 + l); return SEQ[i].k; }
        }
        /* unknown: drop the sequence up to its last letter or ~ */
        int n = 1; while (n < in_n && n < 8) { int ch = ib[n++]; if (n > 2 && ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '~')) break; }
        eat(n); return -1;
    }
    eat(1);
    if (c == 17 || c == 3) { quit = 1; return -1; }   /* Ctrl-Q, Ctrl-C */
    if (c == '\r' || c == '\n') return K_ENTER;
    if (c == 127 || c == 8) return K_BS;
    return c;
}

/* ---------- the rest of the hardware ---------- */
int plat_battery(void) {
    DIR *d = opendir("/sys/class/power_supply");
    if (!d) return -1;
    struct dirent *e; int pct = -1;
    while ((e = readdir(d)) && pct < 0) {
        if (e->d_name[0] == '.') continue;
        char p[300]; snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
        FILE *f = fopen(p, "r"); if (f) { if (fscanf(f, "%d", &pct) != 1) pct = -1; fclose(f); }
    }
    closedir(d);
    return pct;
}
static int mhz = 300;
int plat_set_cpu_mhz(int m) { mhz = m; return mhz; }   /* the OS runs the clock */
int plat_cpu_mhz(void) { return mhz; }
void plat_tone(int hz, int ms, int vol) { (void)hz; (void)ms; (void)vol; }

/* ---------- saves: a PicoMarket folder next to the program ---------- */
static char root[512];
static void set_root(void) {
    const char *e = getenv("PICOMARKET_DIR");
    if (e) { snprintf(root, sizeof root, "%s", e); return; }
    char exe[400]; ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) { snprintf(root, sizeof root, "PicoMarket"); return; }
    exe[n] = 0; char *s = strrchr(exe, '/'); if (s) *s = 0;
    snprintf(root, sizeof root, "%s/PicoMarket", exe);
}
static void path(char *b, const char *name) { snprintf(b, 640, "%s/%s", root, name); }
int plat_fs_ready(void) {
    char p[640];
    mkdir(root, 0755); path(p, "Challenges"); mkdir(p, 0755);
    struct stat st; return stat(root, &st) == 0 && S_ISDIR(st.st_mode);
}
void plat_fs_rescan(void) {}
int plat_fs_info(char *buf, int len) {
    int ok = plat_fs_ready();
    snprintf(buf, len, ok ? "Folder %.40s" : "Can't use %.36s", root);
    return ok;
}
void *plat_fopen(const char *name, int write) {
    if (!plat_fs_ready()) return NULL;
    char p[640]; path(p, name);
    return fopen(p, write == 2 ? "ab" : write ? "wb" : "rb");
}
int plat_fwrite(void *f, const void *d, int n) { return (int)fwrite(d, 1, (size_t)n, f); }
int plat_fread(void *f, void *d, int n) { return (int)fread(d, 1, (size_t)n, f); }
int plat_fclose(void *f) { int ok = fflush(f) == 0 && fsync(fileno(f)) == 0; return fclose(f) == 0 && ok; }
int plat_fremove(const char *name) { char p[640]; path(p, name); return remove(p) == 0; }
int plat_dir(const char *sub, int (*cb)(const char *name, void *ctx), void *ctx) {
    if (!plat_fs_ready()) return 0;
    char p[640]; path(p, sub);
    DIR *d = opendir(p); if (!d) return 0;
    struct dirent *e; int n = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        n++;
        if (cb && !cb(e->d_name, ctx)) break;
    }
    closedir(d);
    return n;
}

int main(int argc, char **argv) {
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        printf("PicoMarket for Linux: run it from a console with a framebuffer.\n"
               "  PICOMARKET_FB=/dev/fbN   framebuffer to use (default /dev/fb0)\n"
               "  PICOMARKET_DIR=path      folder for saves (default: PicoMarket/ next to the program)\n"
               "Ctrl-Q or Ctrl-C quits. Your user needs access to the framebuffer (the video group).\n");
        return 0;
    }
    set_root();
    if (!fb_open()) return 1;
    kbd_open();
    atexit(restore);
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig);
    plat_palette_changed();
    ui_init();
    gfx_invalidate();
    const char *frames = getenv("PICOMARKET_FRAMES");   /* tests: stop after N frames */
    long left = frames ? atol(frames) : -1;
    while (!quit && left-- != 0) ui_frame();
    if (U.have_game && plat_fs_ready()) ui_save(0);   /* autosave on the way out */
    if (fb_fd >= 0) fill_all(0);   /* leave the console clean */
    return 0;
}
