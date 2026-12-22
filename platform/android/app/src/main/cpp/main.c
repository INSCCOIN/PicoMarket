/* PicoMarket on Android: the Windows build's picture (view.c) in a
 * SurfaceView. Everything here runs on the one game thread that Game.java
 * owns, except the audio callback. */
#include <jni.h>
#include <android/native_window_jni.h>
#include <aaudio/AAudio.h>
#include <stdatomic.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../../../../../../src/ui.h"
#include "../../../../../../src/settings.h"
#include "../../../../../windows/view.h"
#include "touch.h"

/* ---------- time: stops while the app is in the background ---------- */
static uint32_t gone_ms, stop_at; static int stopped;
static uint32_t mono(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}
uint32_t plat_ms(void) { return (stopped ? stop_at : mono()) - gone_ms; }
static void clock_run(int on) {
    if (!on && !stopped) { stop_at = mono(); stopped = 1; }
    else if (on && stopped) { gone_ms += mono() - stop_at; stopped = 0; }
}

/* ---------- the screen ---------- */
static ANativeWindow *win;
static int win_w, win_h;                   /* the buffer size asked for */
static void present(void) {
    if (!win || !bb) return;
    if (win_w != cw_ || win_h != ch_) {
        if (ANativeWindow_setBuffersGeometry(win, cw_, ch_, WINDOW_FORMAT_RGBX_8888) != 0) return;
        win_w = cw_; win_h = ch_;
    }
    ANativeWindow_Buffer b;
    if (ANativeWindow_lock(win, &b, NULL) != 0) return;   /* try again next frame */
    int w = b.width < cw_ ? b.width : cw_, h = b.height < ch_ ? b.height : ch_;
    for (int y = 0; y < h; y++) {
        const uint32_t *s = bb + (size_t)y * cw_;
        uint32_t *d = (uint32_t *)b.bits + (size_t)y * b.stride;
        for (int x = 0; x < w; x++) {
            uint32_t v = s[x];
            d[x] = 0xFF000000u | (v & 0xFF) << 16 | (v & 0xFF00) | (v >> 16 & 0xFF);
        }
    }
    ANativeWindow_unlockAndPost(win);
    need_present = 0;
}
void plat_lcd_done(void) { view_frame(); }

/* ---------- keys ---------- */
static int kq[256], kh, kt;
int plat_key(void) {
    if (kh == kt) return -1;
    int k = kq[kh]; kh = (kh + 1) % 256; return k;
}
void plat_idle(void) {}                    /* Game.java sleeps between frames */

/* ---------- the rest of the hardware ---------- */
int plat_battery(void) { return -1; }      /* the phone shows its own */
static int mhz = 300;
int plat_set_cpu_mhz(int m) { mhz = m; return mhz; }
int plat_cpu_mhz(void) { return mhz; }

/* ---------- sound: square-wave notes, one after another ---------- */
#define NQ 64
static struct { int hz, ms, vol; } nq[NQ];
static atomic_int nh, nt, a_lost;
static AAudioStream *au; static int au_on; static uint32_t au_last;
static struct { int left, total, vol; float ph, step; } cur;   /* the callback's own */
static aaudio_data_callback_result_t au_data(AAudioStream *s, void *u, void *data, int32_t n) {
    (void)u;
    float *o = data; int rate = AAudioStream_getSampleRate(s);
    for (int i = 0; i < n; i++) {
        if (cur.left <= 0) {
            int h = atomic_load(&nh);
            if (h == atomic_load(&nt)) { o[i] = 0; continue; }
            cur.total = cur.left = (int)((long long)nq[h].ms * rate / 1000);
            cur.vol = nq[h].hz > 0 ? nq[h].vol : 0;
            cur.step = (float)nq[h].hz / rate; cur.ph = 0;
            atomic_store(&nh, (h + 1) % NQ);
            if (cur.left <= 0) { o[i] = 0; continue; }
        }
        int done = cur.total - cur.left, edge = rate / 500;     /* 2 ms in and out: no clicks */
        int e = done < cur.left ? done : cur.left;
        float g = 0.02f * cur.vol * (e < edge ? (float)e / edge : 1);
        o[i] = cur.ph < 0.5f ? g : -g;
        cur.ph += cur.step; if (cur.ph >= 1) cur.ph -= 1;
        cur.left--;
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void au_error(AAudioStream *s, void *u, aaudio_result_t e) { (void)s; (void)u; (void)e; atomic_store(&a_lost, 1); }
static void au_close(void) { if (au) { AAudioStream_close(au); au = NULL; } au_on = 0; cur.left = 0; }
static int au_open(void) {
    AAudioStreamBuilder *b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return 0;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 1);
    AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setDataCallback(b, au_data, NULL);
    AAudioStreamBuilder_setErrorCallback(b, au_error, NULL);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &au);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) { au = NULL; return 0; }
    return 1;
}
void plat_tone(int hz, int ms, int vol) {
    if (ms <= 0 || stopped) return;
    if (atomic_exchange(&a_lost, 0)) au_close();     /* headphones in or out: a new stream */
    if (!au && !au_open()) return;
    int t = atomic_load(&nt), n = (t + 1) % NQ;
    if (n == atomic_load(&nh)) return;
    nq[t].hz = hz; nq[t].ms = ms; nq[t].vol = vol < 0 ? 0 : vol > 10 ? 10 : vol;
    atomic_store(&nt, n);
    if (!au_on) au_on = AAudioStream_requestStart(au) == AAUDIO_OK;
    au_last = plat_ms();
}
static void sound_rest(void) {             /* quiet for a while: let the audio hardware sleep */
    if (au && plat_ms() - au_last > 4000 && atomic_load(&nh) == atomic_load(&nt)) au_close();
}

/* ---------- saves: <app files>/PicoMarket ---------- */
static char root[512];
static void path(char *b, size_t n, const char *name) { snprintf(b, n, "%s/%s", root, name); }
int plat_fs_ready(void) {
    if (!root[0]) return 0;
    char c[600]; path(c, sizeof c, "Challenges");
    if (mkdir(root, 0700) && errno != EEXIST) return 0;
    return !mkdir(c, 0700) || errno == EEXIST;
}
void plat_fs_rescan(void) {}
int plat_fs_info(char *buf, int len) { snprintf(buf, (size_t)len, "On this phone (Files: back up)"); return plat_fs_ready(); }
/* a save is written beside the old file and swapped in when complete, so
 * being killed half way never costs a game */
typedef struct { FILE *f; char tmp[640], dst[600]; int bad; } File;
void *plat_fopen(const char *name, int write) {
    if (!plat_fs_ready()) return NULL;
    File *o = calloc(1, sizeof *o);
    if (!o) return NULL;
    path(o->dst, sizeof o->dst, name);
    if (write == 1) snprintf(o->tmp, sizeof o->tmp, "%s.part", o->dst);
    o->f = fopen(write == 1 ? o->tmp : o->dst, write == 2 ? "ab" : write ? "wb" : "rb");
    if (!o->f) { free(o); return NULL; }
    return o;
}
int plat_fwrite(void *h, const void *d, int n) {
    File *o = h; int w = (int)fwrite(d, 1, (size_t)n, o->f);
    if (w != n) o->bad = 1;
    return w;
}
int plat_fread(void *h, void *d, int n) { return (int)fread(d, 1, (size_t)n, ((File *)h)->f); }
int plat_fclose(void *h) {
    File *o = h;
    int ok = !o->bad && fflush(o->f) == 0;
    if (o->tmp[0] && ok) ok = fsync(fileno(o->f)) == 0;
    ok = fclose(o->f) == 0 && ok;
    if (o->tmp[0]) { if (ok) ok = rename(o->tmp, o->dst) == 0; else remove(o->tmp); }
    free(o);
    return ok;
}
int plat_fremove(const char *name) { char p[600]; path(p, sizeof p, name); return remove(p) == 0; }
int plat_dir(const char *sub, int (*cb)(const char *name, void *ctx), void *ctx) {
    char p[600]; path(p, sizeof p, sub);
    DIR *d = opendir(p); if (!d) return 0;
    int n = 0; struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (e->d_name[0] == '.' || (l > 5 && !strcmp(e->d_name + l - 5, ".part"))) continue;
        char q[900]; struct stat st; snprintf(q, sizeof q, "%s/%s", p, e->d_name);
        if (stat(q, &st) || S_ISDIR(st.st_mode)) continue;
        n++;
        if (cb && !cb(e->d_name, ctx)) break;
    }
    closedir(d);
    return n;
}

/* ---------- what Game.java calls ---------- */
#define FN(name) JNICALL Java_com_insccoin_picomarket_Game_##name
static int started;
static char status[2048];

JNIEXPORT void FN(nInit)(JNIEnv *env, jclass c, jstring dir, jfloat density) {
    (void)c;
    touch_setup(density);
    view_px = (int)(density + 0.5f); if (view_px < 1) view_px = 1;
    if (started) return;                   /* the activity came back; the game never left */
    started = 1;
    const char *d = (*env)->GetStringUTFChars(env, dir, NULL);
    if (d) { snprintf(root, sizeof root, "%s", d); (*env)->ReleaseStringUTFChars(env, dir, d); }
    ui_init();
    plat_palette_changed();
}
JNIEXPORT void FN(nSurface)(JNIEnv *env, jclass c, jobject surface, jint w, jint h) {
    (void)c;
    if (win) { ANativeWindow_release(win); win = NULL; }
    win_w = win_h = 0;
    if (!surface || w < 1 || h < 1) return;
    win = ANativeWindow_fromSurface(env, surface);
    if (w != ww_ || h != wh_) view_resize(w, h);
    view_redraw(); U.dirty = 1; need_present = 1;
}
JNIEXPORT void FN(nKey)(JNIEnv *env, jclass c, jint k) {
    (void)env; (void)c;
    int n = (kt + 1) % 256; if (n != kh) { kq[kt] = k; kt = n; }
}
JNIEXPORT void FN(nGlobal)(JNIEnv *env, jclass c, jint k) { (void)env; (void)c; ui_touch_global(k); }
JNIEXPORT void FN(nTab)(JNIEnv *env, jclass c, jint k) { (void)env; (void)c; ui_touch_tab(k); }
JNIEXPORT void FN(nTouch)(JNIEnv *env, jclass c, jint act, jfloat x, jfloat y, jfloat span, jint ms) {
    (void)env; (void)c; touch_event(act, x, y, span, (uint32_t)ms);
}
/* going to the background: save, then stop the clock; and back */
JNIEXPORT void FN(nActive)(JNIEnv *env, jclass c, jboolean on) {
    (void)env; (void)c;
    if (!on) {
        /* Help and Saves on the title menu make a throwaway world: an untouched
         * day-one game must never replace a real autosave */
        int touched = G.day > 0 || G.hour > 0 || G.acc[0].trades > 0;
        if (started && U.have_game && G.magic && touched && !stopped) ui_save(0);
        settings_save();
        au_close();
    }
    clock_run(on);
    U.dirty = 1;
}
JNIEXPORT void FN(nReload)(JNIEnv *env, jclass c) {   /* files were imported */
    (void)env; (void)c;
    settings_load(); settings_apply(); U.dirty = 1;
    ui_msg(C_UP, "Files imported");
}
/* one frame. Returns how long to rest, in ms; +1000 when the status changed. */
JNIEXPORT jint FN(nFrame)(JNIEnv *env, jclass c) {
    (void)env; (void)c;
    int moving = touch_frame(mono());
    ui_frame();
    for (int i = 0; i < 400 && ui_touch_busy(); i++) ui_frame();   /* the selection jumps to the tapped row */
    if (need_present) present();
    sound_rest();
    static char now[2048];
    int n = snprintf(now, sizeof now, "%d|%d|%d|%d", ui_touch_hub(), U.running, ui_touch_typing(), U.screen == SCR_MENU);
    static const uint8_t COL[] = { C_BG, C_PANEL, C_FG, C_DIM, C_HI, C_DARK, C_UP, C_DN };
    for (unsigned i = 0; i < sizeof COL; i++) n += snprintf(now + n, sizeof now - (size_t)n, "|%06X", (unsigned)PALETTE[COL[i]] & 0xFFFFFF);
    n += snprintf(now + n, sizeof now - (size_t)n, "\n");
    ui_touch_buttons(now + n, (int)sizeof now - n);
    int changed = strcmp(now, status) != 0;
    if (changed) strcpy(status, now);
    int rest = moving || need_present || touch_pending() ? 4 : U.running && in_game_screen() ? (speed_ms() ? 12 : 1) : 40;
    return rest + (changed ? 1000 : 0);
}
JNIEXPORT jstring FN(nStatus)(JNIEnv *env, jclass c) { (void)c; return (*env)->NewStringUTF(env, status); }
