/* 4-bit framebuffer with row checksums so only changed rows go to the LCD. */
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "gfx.h"
#include "font6x12.h"
#include "platform.h"

const uint32_t PALETTE[16] = {
    0x0B0F14, 0xE8ECEF, 0x8A949E, 0x39424B, 0x3DDC84, 0xFF5C5C, 0x123A24, 0x4A1A1A,
    0xFFD166, 0x5BC8F5, 0x1C3A5E, 0xD07CFF, 0xFF9F43, 0x24486E, 0xC0C8D0, 0x161D26
};

static uint8_t fb[SCR_W / 2 * SCR_H];
static uint32_t row_sum[SCR_H];

static inline void put(int x, int y, int c) {
    uint8_t *p = &fb[y * (SCR_W / 2) + (x >> 1)];
    if (x & 1) *p = (*p & 0xF0) | (c & 15);
    else       *p = (*p & 0x0F) | ((c & 15) << 4);
}

void gfx_pixel(int x, int y, int c) {
    if ((unsigned)x < SCR_W && (unsigned)y < SCR_H) put(x, y, c);
}

void gfx_clear(int c) { memset(fb, (c << 4) | c, sizeof fb); }

void gfx_fill(int x, int y, int w, int h, int c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCR_W) w = SCR_W - x;
    if (y + h > SCR_H) h = SCR_H - y;
    if (w <= 0 || h <= 0) return;
    for (int yy = y; yy < y + h; yy++) {
        int xx = x, e = x + w;
        if (xx & 1) put(xx++, yy, c);
        int n = (e - xx) / 2;
        if (n > 0) { memset(&fb[yy * (SCR_W / 2) + xx / 2], (c << 4) | c, n); xx += n * 2; }
        if (xx < e) put(xx, yy, c);
    }
}

void gfx_line(int x0, int y0, int x1, int y1, int c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_char_px(int x, int y, char ch, int fg, int bg) {
    unsigned char u = (unsigned char)ch;
    if (u < 32 || u > 126) u = '?';
    const uint8_t *g = font6x12[u - 32];
    for (int r = 0; r < CH; r++) {
        uint8_t bits = g[r];
        for (int c = 0; c < CW; c++) {
            if (bits & (0x80 >> c)) gfx_pixel(x + c, y + r, fg);
            else if (bg >= 0) gfx_pixel(x + c, y + r, bg);
        }
    }
}

void gfx_char_scaled(int x, int y, char ch, int scale, int fg) {
    unsigned char u = (unsigned char)ch;
    if (u < 32 || u > 126) return;
    const uint8_t *g = font6x12[u - 32];
    for (int r = 0; r < CH; r++)
        for (int c = 0; c < CW; c++)
            if (g[r] & (0x80 >> c)) gfx_fill(x + c * scale, y + r * scale, scale, scale, fg);
}

void gfx_text_px(int x, int y, const char *s, int fg, int bg) {
    for (; *s; s++, x += CW) gfx_char_px(x, y, *s, fg, bg);
}

int gfx_text(int col, int row, const char *s, int fg, int bg) {
    int n = 0;
    for (; *s && col < COLS; s++, col++, n++)
        gfx_char_px(col * CW + 1, TOP + row * CH, *s, fg, bg);
    return n;
}

int gfx_textf(int col, int row, int fg, int bg, const char *fmt, ...) {
    char buf[96];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return gfx_text(col, row, buf, fg, bg);
}

void gfx_rows(int row, int nrows, int bg) {
    gfx_fill(0, TOP + row * CH, SCR_W, nrows * CH, bg);
}

void gfx_flush(int force) {
    for (int y = 0; y < SCR_H; y++) {
        const uint8_t *r = &fb[y * (SCR_W / 2)];
        uint32_t h = 2166136261u;
        for (int i = 0; i < SCR_W / 2; i++) { h ^= r[i]; h *= 16777619u; }
        if (!force && h == row_sum[y]) continue;
        row_sum[y] = h;
        plat_lcd_row(y, r);
    }
    plat_lcd_done();
}
