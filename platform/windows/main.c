/* PicoMarket for Windows: one window, plain Win32 (no runtime to install).
 * The game's 320x320 picture is scaled up by a whole number (3x = 960x960 on
 * a 1080p screen) and sits in the middle; the space either side holds live
 * panels: your money, holdings and the news on the left, the market, movers,
 * the economy and your watchlist on the right.
 *   F11 or Alt+Enter   full screen on/off
 *   Ctrl+Q / closing the window   quit (the game autosaves)
 * Saves go to a PicoMarket folder next to picomarket.exe. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <direct.h>
#include "../../src/ui.h"
#include "../../src/settings.h"
#include "view.h"
#define WIN_BUILD "13"                 /* shown in the title bar: which exe is running */

/* ---------- time ---------- */
uint32_t plat_ms(void) { return (uint32_t)GetTickCount(); }

/* ---------- the window ---------- */
static HWND wnd;
static volatile int quit;
static void pump(void);
static void blit(HDC dc) {
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = cw_; bi.bmiHeader.biHeight = -ch_;   /* top-down rows */
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    RECT rc; GetClientRect(wnd, &rc);
    /* a fractional text size: the buffer is bigger than the window; average it down */
    SetStretchBltMode(dc, cw_ == rc.right && ch_ == rc.bottom ? COLORONCOLOR : HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchDIBits(dc, 0, 0, rc.right, rc.bottom, 0, 0, cw_, ch_, bb, &bi, DIB_RGB_COLORS, SRCCOPY);
}
/* show the back buffer: through WM_PAINT, which Windows also uses after
 * resizes and the switch to full screen */
static void present(void) {
    if (!wnd || !bb) return;
    need_present = 0;
    InvalidateRect(wnd, NULL, FALSE);
    UpdateWindow(wnd);
}

void plat_lcd_done(void) { view_frame(); if (need_present) present(); }
static void layout(void) {
    RECT rc; GetClientRect(wnd, &rc);
    view_resize(rc.right - rc.left, rc.bottom - rc.top);
}

/* ---------- full screen ---------- */
static int full;
static WINDOWPLACEMENT wp_saved;
static void toggle_full(void) {
    DWORD st = (DWORD)GetWindowLongPtr(wnd, GWL_STYLE);
    if (!full) {
        MONITORINFO mi; memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi;
        wp_saved.length = sizeof wp_saved;
        if (GetWindowPlacement(wnd, &wp_saved) && GetMonitorInfo(MonitorFromWindow(wnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongPtr(wnd, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            full = 1;
        }
    } else {
        SetWindowLongPtr(wnd, GWL_STYLE, st | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(wnd, &wp_saved);
        SetWindowPos(wnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        full = 0;
    }
}

/* ---------- the keyboard ---------- */
static int kq[64], kh, kt;
static void kpush(int k) { int n = (kt + 1) % 64; if (n != kh) { kq[kt] = k; kt = n; } }
int plat_key(void) {
    pump();
    if (kh == kt) return -1;
    int k = kq[kh]; kh = (kh + 1) % 64; return k;
}
/* ---------- the mouse ---------- */
static int mq[32][3], mh, mt;
static void mpush(int m, int x, int y) {
    int last = (mt + 31) % 32;
    if ((m == M_WHEEL_UP || m == M_WHEEL_DOWN) && mh != mt && mq[last][0] == m) return;   /* one wheel step a frame at most */
    if (m == M_MOVE && mh != mt && mq[last][0] == M_MOVE) { mq[last][1] = x; mq[last][2] = y; return; }   /* only the latest move */
    int n = (mt + 1) % 32; if (n != mh) { mq[mt][0] = m; mq[mt][1] = x; mq[mt][2] = y; mt = n; } }
int plat_mouse(int *x, int *y) {
    pump();
    if (mh == mt) return -1;
    int *e = mq[mh]; mh = (mh + 1) % 32; *x = e[1]; *y = e[2]; return e[0];
}
static int wheel_acc, mouse_tracking;

static int vk_map(WPARAM vk) {
    switch (vk) {
        case VK_UP: return K_UP; case VK_DOWN: return K_DOWN; case VK_LEFT: return K_LEFT; case VK_RIGHT: return K_RIGHT;
        case VK_HOME: return K_HOME; case VK_END: return K_END; case VK_PRIOR: return K_PGUP; case VK_NEXT: return K_PGDN;
        case VK_DELETE: return K_DEL; case VK_ESCAPE: return K_ESC; case VK_RETURN: return K_ENTER;
        case VK_BACK: return K_BS; case VK_TAB: return K_TAB;
        case VK_F1: return K_F1; case VK_F2: return K_F2; case VK_F3: return K_F3; case VK_F4: return K_F4;
        case VK_F5: return K_F5; case VK_F6: return K_F6; case VK_F7: return K_F7; case VK_F8: return K_F8;
        case VK_F9: return K_F9; case VK_F10: return K_F10; case VK_F12: return K_F12;
    }
    return 0;
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE: quit = 1; return 0;
        case WM_SIZE: if (wnd && wp != SIZE_MINIMIZED) { layout(); view_redraw(); U.dirty = 1; InvalidateRect(h, NULL, FALSE); } return 0;
        case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); if (bb) blit(dc); EndPaint(h, &ps); return 0; }
        case WM_ERASEBKGND: return 1;
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN) { toggle_full(); return 0; }              /* Alt+Enter */
            if (wp == VK_F10) { kpush(K_F10); return 0; }                  /* F10 is a system key */
            if (wp == VK_F4) break;                                         /* Alt+F4 closes */
            return 0;
        case WM_SYSCHAR: return 0;
        case WM_KEYDOWN: {
            if (wp == VK_F11) { toggle_full(); return 0; }
            if (wp == 'Q' && (GetKeyState(VK_CONTROL) & 0x8000)) { quit = 1; return 0; }
            int k = vk_map(wp);
            if (k) kpush(k);
            return 0;
        }
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {
            int x, y;
            if (view_hit((short)LOWORD(lp), (short)HIWORD(lp), &x, &y)) mpush(msg == WM_LBUTTONDOWN ? M_LEFT : M_RIGHT, x, y);
            if (msg == WM_LBUTTONDOWN) SetCapture(h);   /* a drag keeps going outside the window */
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = 0, y = 0;
            ReleaseCapture();
            if (!view_hit((short)LOWORD(lp), (short)HIWORD(lp), &x, &y)) { x = -1; y = -1; }
            mpush(M_LEFT_UP, x, y);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!mouse_tracking) {
                TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
                mouse_tracking = TrackMouseEvent(&t);
            }
            int x, y;
            if (view_hit((short)LOWORD(lp), (short)HIWORD(lp), &x, &y)) mpush(M_MOVE, x, y);
            else mpush(M_LEAVE, 0, 0);
            return 0;
        }
        case WM_MOUSELEAVE: {
            mpush(M_LEAVE, 0, 0);
            mouse_tracking = 0;
            return 0;
        }
        case WM_MOUSEWHEEL:
            wheel_acc += GET_WHEEL_DELTA_WPARAM(wp);
            while (wheel_acc >= WHEEL_DELTA) { wheel_acc -= WHEEL_DELTA; mpush(M_WHEEL_UP, 0, 0); }
            while (wheel_acc <= -WHEEL_DELTA) { wheel_acc += WHEEL_DELTA; mpush(M_WHEEL_DOWN, 0, 0); }
            return 0;
        case WM_CHAR:
            if (wp >= 32 && wp < 127) kpush((int)wp);
            return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

static void pump(void) {
    MSG m;
    while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
}
void plat_idle(void) { pump(); Sleep(4); }

/* ---------- the rest of the hardware ---------- */
int plat_battery(void) {
    SYSTEM_POWER_STATUS s;
    if (GetSystemPowerStatus(&s) && s.BatteryLifePercent <= 100 && !(s.BatteryFlag & 128)) return s.BatteryLifePercent;
    return -1;
}
static int mhz = 300;
int plat_set_cpu_mhz(int m) { mhz = m; return mhz; }
int plat_cpu_mhz(void) { return mhz; }
/* ---------- sound: the PicoCalc's square-wave notes, through waveOut ----------
 * plat_tone queues a note; a thread keeps a few short buffers playing, filled
 * from the queue (silence when it is empty). */
#define SR      22050
#define NBUF    4
#define BUFN    (SR / 50)                /* 20 ms a buffer */
static struct { int hz, n, vol; } nq[64];
static int nqh, nqt;
static CRITICAL_SECTION nq_lock;
static HWAVEOUT wo;
static HANDLE wo_ev;
static short wbuf[NBUF][BUFN];
static WAVEHDR whdr[NBUF];
static int cur_hz, cur_n, cur_len, cur_vol;
static double phase;

static void synth(short *out, int n) {
    for (int i = 0; i < n; i++) {
        if (cur_n <= 0) {
            EnterCriticalSection(&nq_lock);
            if (nqh != nqt) { cur_hz = nq[nqh].hz; cur_len = cur_n = nq[nqh].n; cur_vol = nq[nqh].vol; nqh = (nqh + 1) % 64; }
            LeaveCriticalSection(&nq_lock);
            if (cur_n <= 0) { out[i] = 0; continue; }
        }
        int t = cur_len - cur_n;                       /* a 2 ms ramp at each end: no clicks */
        int ramp = SR / 500, env = t < ramp ? t : cur_n < ramp ? cur_n : ramp;
        double amp = cur_hz > 0 ? 1100.0 * cur_vol * env / ramp : 0;
        phase += (double)cur_hz / SR; if (phase >= 1) phase -= 1;
        out[i] = (short)(phase < 0.5 ? amp : -amp);
        cur_n--;
    }
}
static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    for (;;) {
        WaitForSingleObject(wo_ev, 50);
        for (int b = 0; b < NBUF; b++) {
            if (!(whdr[b].dwFlags & WHDR_DONE)) continue;
            synth(wbuf[b], BUFN);
            whdr[b].dwFlags &= ~WHDR_DONE;
            waveOutWrite(wo, &whdr[b], sizeof whdr[b]);
        }
    }
    return 0;
}
static void audio_init(void) {
    InitializeCriticalSection(&nq_lock);
    WAVEFORMATEX f; memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 1; f.nSamplesPerSec = SR; f.wBitsPerSample = 16;
    f.nBlockAlign = 2; f.nAvgBytesPerSec = SR * 2;
    wo_ev = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, (DWORD_PTR)wo_ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { wo = NULL; return; }
    for (int b = 0; b < NBUF; b++) {
        memset(&whdr[b], 0, sizeof whdr[b]);
        whdr[b].lpData = (LPSTR)wbuf[b]; whdr[b].dwBufferLength = sizeof wbuf[b];
        waveOutPrepareHeader(wo, &whdr[b], sizeof whdr[b]);
        whdr[b].dwFlags |= WHDR_DONE;            /* ready to fill */
    }
    CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    SetEvent(wo_ev);
}
void plat_tone(int hz, int ms, int vol) {
    if (!wo || ms <= 0) return;
    if (vol < 0) vol = 0;
    if (vol > 10) vol = 10;
    EnterCriticalSection(&nq_lock);
    int n = (nqt + 1) % 64;
    if (n != nqh) { nq[nqt].hz = hz; nq[nqt].n = SR * ms / 1000; nq[nqt].vol = vol; nqt = n; }
    LeaveCriticalSection(&nq_lock);
}

/* ---------- saves: a PicoMarket folder next to the program ---------- */
static char root[MAX_PATH + 32];
static void set_root(void) {
    const char *e = getenv("PICOMARKET_DIR");
    if (e) { snprintf(root, sizeof root, "%s", e); return; }
    char exe[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
    if (!n || n >= sizeof exe) { snprintf(root, sizeof root, "PicoMarket"); return; }
    char *s = strrchr(exe, '\\'); if (s) *s = 0;
    snprintf(root, sizeof root, "%s\\PicoMarket", exe);
}
static void path(char *b, const char *name) {
    snprintf(b, MAX_PATH + 96, "%s\\%s", root, name);
    for (char *c = b; *c; c++) if (*c == '/') *c = '\\';
}
int plat_fs_ready(void) {
    char p[MAX_PATH + 96];
    _mkdir(root); path(p, "Challenges"); _mkdir(p);
    DWORD a = GetFileAttributesA(root);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
void plat_fs_rescan(void) {}
int plat_fs_info(char *buf, int len) {
    int ok = plat_fs_ready();
    snprintf(buf, len, ok ? "Folder %.40s" : "Can't use %.36s", root);
    return ok;
}
void *plat_fopen(const char *name, int write) {
    if (!plat_fs_ready()) return NULL;
    char p[MAX_PATH + 96]; path(p, name);
    return fopen(p, write == 2 ? "ab" : write ? "wb" : "rb");
}
int plat_fwrite(void *f, const void *d, int n) { return (int)fwrite(d, 1, (size_t)n, f); }
int plat_fread(void *f, void *d, int n) { return (int)fread(d, 1, (size_t)n, f); }
int plat_fclose(void *f) { int ok = fflush(f) == 0; return fclose(f) == 0 && ok; }
int plat_fremove(const char *name) { char p[MAX_PATH + 96]; path(p, name); return remove(p) == 0; }
int plat_dir(const char *sub, int (*cb)(const char *name, void *ctx), void *ctx) {
    if (!plat_fs_ready()) return 0;
    char p[MAX_PATH + 96], q[MAX_PATH + 100]; path(p, sub);
    snprintf(q, sizeof q, "%s\\*", p);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(q, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (fd.cFileName[0] == '.' || (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        n++;
        if (cb && !cb(fd.cFileName, ctx)) break;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

/* ---------- start ---------- */
int main(void) {
    HINSTANCE hi = GetModuleHandle(NULL);
    {   /* real pixels on scaled (125%, 150%) displays */
        HMODULE u = LoadLibraryA("user32.dll");
        BOOL (WINAPI *aware)(void) = u ? (BOOL (WINAPI *)(void))(void *)GetProcAddress(u, "SetProcessDPIAware") : NULL;
        if (aware) aware();
    }
    set_root();
    WNDCLASSA wc; memset(&wc, 0, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW; wc.lpfnWndProc = wndproc; wc.hInstance = hi; wc.lpszClassName = "PicoMarket";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(hi, MAKEINTRESOURCE(1));
    if (!wc.hIcon) wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassA(&wc);
    /* a window filling most of the screen; F11 makes it full */
    RECT wa; SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = (wa.right - wa.left) * 85 / 100, wh = (wa.bottom - wa.top) * 85 / 100;
    wnd = CreateWindowA("PicoMarket", "PicoMarket (Windows build " WIN_BUILD ")", WS_OVERLAPPEDWINDOW,
                        wa.left + ((wa.right - wa.left) - ww) / 2, wa.top + ((wa.bottom - wa.top) - wh) / 2, ww, wh,
                        NULL, NULL, hi, NULL);
    if (!wnd) return 1;
    {   /* the title bar and taskbar get the PM icon at their own sizes */
        HICON sm = (HICON)LoadImageA(hi, MAKEINTRESOURCEA(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        HICON bg = (HICON)LoadImageA(hi, MAKEINTRESOURCEA(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
        if (sm) SendMessage(wnd, WM_SETICON, ICON_SMALL, (LPARAM)sm);
        if (bg) SendMessage(wnd, WM_SETICON, ICON_BIG, (LPARAM)bg);
    }
    layout();
    ShowWindow(wnd, SW_SHOW);
    if (getenv("PICOMARKET_FULL")) toggle_full();
    plat_palette_changed();
    audio_init();
    ui_init();
    gfx_invalidate();
    const char *frames = getenv("PICOMARKET_FRAMES");   /* tests: stop after N frames */
    long left = frames ? atol(frames) : -1;
    const char *keys = getenv("PICOMARKET_KEYS");      /* tests: keys to press, ~ = Enter, ` = Esc, > = Right */
    long fr = 0;
    while (!quit && left-- != 0) {
        pump();
        if (keys && *keys && ++fr % 20 == 0) { char c = *keys++; kpush(c == '~' ? K_ENTER : c == '`' ? K_ESC : c == '>' ? K_RIGHT : c); }
        ui_frame();
    }
    if (U.have_game && plat_fs_ready()) ui_save(0);       /* autosave on the way out */
    DestroyWindow(wnd);
    return 0;
}
