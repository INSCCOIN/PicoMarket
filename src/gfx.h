#pragma once
#include <stdint.h>

/* The screen is 320x320 (53x26 text cells) on the PicoCalc. On Windows it
 * follows the window: gfx_set_size picks a bigger grid and the screens lay
 * themselves out across it. */
#define SCR_MAX_W 1920
#define SCR_MAX_H 1080
extern int scr_w, scr_h;
#define SCR_W scr_w
#define SCR_H scr_h
#define CW 6
#define CH 12
#define COLS (scr_w / CW)
#define ROWS ((scr_h - 4) / CH)
#define WIDE (COLS >= 100)
#define TALL (!WIDE && ROWS >= 36)   /* a phone held upright: narrow, with rows to spare */
#define R_STAT (ROWS - 2)        /* the status bar */
#define R_KEYS (ROWS - 1)        /* the key hints */
#define R_END  (ROWS - 2)        /* content rows end before this (was 24) */      /* room for a second pane beside the main one */
int  gfx_off_x(void), gfx_off_y(void);   /* where a gfx_view starts: clicks are in frame pixels */
void gfx_set_size(int w, int h);   /* the window's grid, in pixels; clamped to 320..SCR_MAX */
void gfx_use_full(int full);       /* this frame: the window's grid (1) or the 320x320 one (0) */
extern int gfx_full_w, gfx_full_h;
/* draw into a rectangle of the frame as if it were the whole screen (a
 * dialog); COLS and ROWS follow it until gfx_view_end or the next flush */
void gfx_view(int x, int y, int w, int h);
void gfx_view_end(void);
#define TOP 4            /* pixel offset of text row 0 */

/* What each colour means, on every screen (themes change the shades, never the jobs):
 *   C_UP / C_DN      gains and losses, buy and sell; nothing else
 *   C_UPBG / C_DNBG  their tints: a price that just moved, a message band
 *   C_ORANGE         money at risk: loans, margin, stops, warnings, the paused clock
 *   C_HI             the accent: the open tab, keys, the selection marker
 *   C_CYAN           crypto, and a second data series next to the main one
 *   C_MAG            admin and revealed (cheat) information
 *   C_FG / C_DIM / C_DARK / C_LIGHT   text by importance; C_PANEL / C_SEL / C_BAR   surfaces */
enum { C_BG, C_FG, C_DIM, C_DARK, C_UP, C_DN, C_UPBG, C_DNBG,
       C_HI, C_CYAN, C_BAR, C_MAG, C_ORANGE, C_SEL, C_LIGHT, C_PANEL };

void gfx_clear(int c);
void gfx_fill(int x, int y, int w, int h, int c);
void gfx_pixel(int x, int y, int c);
void gfx_line(int x0, int y0, int x1, int y1, int c);
void gfx_char_px(int x, int y, char ch, int fg, int bg);   /* bg < 0 = transparent */
void gfx_char_scaled(int x, int y, char ch, int scale, int fg);
void gfx_text_px(int x, int y, const char *s, int fg, int bg);
/* cell coordinates; returns columns written */
int  gfx_text(int col, int row, const char *s, int fg, int bg);
int  gfx_textf(int col, int row, int fg, int bg, const char *fmt, ...);
void gfx_rows(int row, int nrows, int bg);                  /* clear whole text rows */
void gfx_flush(int force);
void gfx_box(int x, int y, int w, int h, int c);
void gfx_round(int x, int y, int w, int h, int c);          /* filled, corners cut */
void gfx_dither(int x, int y, int w, int h, int c1, int c2);
void gfx_shadow(int x, int y, int w, int h);                /* half-tone drop shadow */
void gfx_set_font(int f);                                   /* 0 Spleen, 1 Tamzen, 2 Gohu, 3 Crisp */
void gfx_invalidate(void);                                  /* resend every row */
int  gfx_row_y(int row);                                    /* text row -> pixel y */
#define ROWY(r) gfx_row_y(r)
int gfx_get(int x, int y);        /* a frame pixel's colour index */
int gfx_png(const char *name, int x, int y, int w, int h, int scale);   /* part of the frame to a PNG file; 1 = ok */
/* the selection bars (C_SEL fills a row high) drawn in this frame, in frame
 * pixels: the mouse uses them to move a list's selection to a clicked row */
typedef struct { short x, y, w, h; } GRect;
#define GFX_NSEL 16
extern GRect gfx_sel[GFX_NSEL];
extern int gfx_nsel;
extern int gfx_bold, gfx_tabs_bottom;
