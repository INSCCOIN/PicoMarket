/* What the game needs from the hardware (PicoCalc or desktop harness). */
#pragma once
#include <stdint.h>

/* key codes follow the PicoCalc keyboard firmware */
#define K_BS     0x08
#define K_TAB    0x09
#define K_ENTER  0x0A
#define K_ESC    0xB1
#define K_LEFT   0xB4
#define K_UP     0xB5
#define K_DOWN   0xB6
#define K_RIGHT  0xB7
#define K_DEL    0xD4
#define K_HOME   0xD2
#define K_END    0xD5
#define K_PGUP   0xD6
#define K_PGDN   0xD7
#define K_F1     0x81
#define K_F2     0x82
#define K_F3     0x83
#define K_F4     0x84
#define K_F5     0x85
#define K_F6     0x86
#define K_F7     0x87
#define K_F8     0x88
#define K_F9     0x89
#define K_F10    0x90

uint32_t plat_ms(void);
int      plat_key(void);                      /* -1 when no key waiting */
void     plat_lcd_row(int y, const uint8_t *row4);  /* 320 px, 4 bpp, high nibble first */
void     plat_lcd_done(void);
int      plat_battery(void);                  /* percent, -1 unknown */
int      plat_store_write(int slot, const void *data, uint32_t len);
int      plat_store_read(int slot, void *data, uint32_t len);
int      plat_store_slots(void);
void     plat_idle(void);                     /* nap a little when nothing to do */

extern const uint32_t PALETTE[16];            /* 0xRRGGBB */
