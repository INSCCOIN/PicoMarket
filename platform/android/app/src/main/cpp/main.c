/* PicoMarket on Android: time, sound and files for the game (api.c). It all
 * runs on the one game thread that Game.java owns, except the audio callback. */
#include <jni.h>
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
#include "api.h"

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

/* ---------- the old handheld's screen and keys: not used ---------- */
void plat_lcd_row(int y, const uint8_t *row4) { (void)y; (void)row4; }
void plat_lcd_done(void) {}
void plat_palette_changed(void) {}
int  plat_key(void) { return -1; }
int  plat_mouse(int *x, int *y) { (void)x; (void)y; return -1; }
void plat_idle(void) {}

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

JNIEXPORT void FN(nInit)(JNIEnv *env, jclass c, jstring dir) {
    (void)c;
    if (started) return;                   /* the activity came back; the game never left */
    started = 1;
    const char *d = (*env)->GetStringUTFChars(env, dir, NULL);
    if (d) { snprintf(root, sizeof root, "%s", d); (*env)->ReleaseStringUTFChars(env, dir, d); }
    api_init();
}
/* returns how long to rest, in ms; +10000 when something changed */
JNIEXPORT jint FN(nTick)(JNIEnv *env, jclass c) {
    (void)env; (void)c;
    int changed = api_tick();
    sound_rest();
    return api_rest() + (changed ? 10000 : 0);
}
static jstring ask(JNIEnv *env, jstring q, const char *(*f)(const char *)) {
    const char *s = (*env)->GetStringUTFChars(env, q, NULL);
    if (!s) return NULL;
    jstring r = (*env)->NewStringUTF(env, f(s));
    (*env)->ReleaseStringUTFChars(env, q, s);
    return r;
}
JNIEXPORT jstring FN(nGet)(JNIEnv *env, jclass c, jstring q) { (void)c; return ask(env, q, api_get); }
JNIEXPORT jstring FN(nDo)(JNIEnv *env, jclass c, jstring q) { (void)c; return ask(env, q, api_do); }
/* to the background: save, then stop the clock; and back */
JNIEXPORT void FN(nActive)(JNIEnv *env, jclass c, jboolean on) {
    (void)env; (void)c;
    if (!on && started && !stopped) { api_leave(); au_close(); }
    clock_run(on);
}
