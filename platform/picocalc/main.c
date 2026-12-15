/* PicoCalc platform layer (Raspberry Pi Pico 2 / Pico 2 W, RP2350).
 *   LCD:      320x320 ST7365P/ILI9488-compatible on SPI1, 18-bit colour
 *   Keyboard: STM32 "south bridge" on I2C1, address 0x1F, FIFO register 0x09
 *   Saves:    slots in the top of the Pico's own flash
 * Pin assignments follow ClockworkPi's published PicoCalc schematic/examples. */
#include <string.h>
#include "pico/stdlib.h"
#include "pico/flash.h"
#include "hardware/spi.h"
#include "hardware/i2c.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"
#include "../../src/ui.h"

/* ---------------- LCD ---------------- */
#define LCD_SPI   spi1
#define LCD_SCK   10
#define LCD_MOSI  11
#define LCD_MISO  12
#define LCD_CS    13
#define LCD_DC    14
#define LCD_RST   15
#ifndef LCD_SPI_HZ
#define LCD_SPI_HZ 20000000   /* ClockworkPi's example ends up near 22 MHz */
#endif

static void lcd_cmd(uint8_t c) {
    gpio_put(LCD_DC, 0); gpio_put(LCD_CS, 0);
    spi_write_blocking(LCD_SPI, &c, 1);
    gpio_put(LCD_CS, 1);
}
static inline void lcd_data(const uint8_t *d, size_t n) {
    gpio_put(LCD_DC, 1); gpio_put(LCD_CS, 0);
    spi_write_blocking(LCD_SPI, d, n);
    gpio_put(LCD_CS, 1);
}
/* command + parameters in one chip-select, as ClockworkPi's driver does */
static void lcd_cmdv(uint8_t c, const uint8_t *d, size_t n) {
    gpio_put(LCD_CS, 0);
    gpio_put(LCD_DC, 0);
    spi_write_blocking(LCD_SPI, &c, 1);
    gpio_put(LCD_DC, 1);
    if (n) spi_write_blocking(LCD_SPI, d, n);
    gpio_put(LCD_CS, 1);
}

static void lcd_init(void) {
    spi_init(LCD_SPI, LCD_SPI_HZ);
    gpio_set_function(LCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(LCD_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(LCD_MISO, GPIO_FUNC_SPI);
    gpio_set_input_hysteresis_enabled(LCD_MISO, true);
    gpio_init(LCD_CS); gpio_set_dir(LCD_CS, GPIO_OUT); gpio_put(LCD_CS, 1);
    gpio_init(LCD_DC); gpio_set_dir(LCD_DC, GPIO_OUT);
    gpio_init(LCD_RST); gpio_set_dir(LCD_RST, GPIO_OUT);
    gpio_put(LCD_RST, 1); sleep_ms(10);
    gpio_put(LCD_RST, 0); sleep_ms(10);
    gpio_put(LCD_RST, 1); sleep_ms(200);

    static const uint8_t pgamma[] = { 0x00,0x03,0x09,0x08,0x16,0x0A,0x3F,0x78,0x4C,0x09,0x0A,0x08,0x16,0x1A,0x0F };
    static const uint8_t ngamma[] = { 0x00,0x16,0x19,0x03,0x0F,0x05,0x32,0x45,0x46,0x04,0x0E,0x0D,0x35,0x37,0x0F };
    lcd_cmdv(0xE0, pgamma, sizeof pgamma);
    lcd_cmdv(0xE1, ngamma, sizeof ngamma);
    lcd_cmdv(0xC0, (const uint8_t[]){ 0x17, 0x15 }, 2);        /* power control 1 */
    lcd_cmdv(0xC1, (const uint8_t[]){ 0x41 }, 1);              /* power control 2 */
    lcd_cmdv(0xC5, (const uint8_t[]){ 0x00, 0x12, 0x80 }, 3);  /* VCOM */
    lcd_cmdv(0x36, (const uint8_t[]){ 0x48 }, 1);              /* MADCTL: MX | BGR */
    lcd_cmdv(0x3A, (const uint8_t[]){ 0x66 }, 1);              /* 18-bit pixels over SPI */
    lcd_cmdv(0xB0, (const uint8_t[]){ 0x00 }, 1);
    lcd_cmdv(0xB1, (const uint8_t[]){ 0xA0 }, 1);
    lcd_cmd(0x21);                                              /* inversion on (panel is inverted) */
    lcd_cmdv(0xB4, (const uint8_t[]){ 0x02 }, 1);
    lcd_cmdv(0xB6, (const uint8_t[]){ 0x02, 0x02, 0x3B }, 3);
    lcd_cmdv(0xB7, (const uint8_t[]){ 0xC6 }, 1);
    lcd_cmdv(0xE9, (const uint8_t[]){ 0x00 }, 1);
    lcd_cmdv(0xF7, (const uint8_t[]){ 0xA9, 0x51, 0x2C, 0x82 }, 4);
    lcd_cmd(0x11); sleep_ms(120);                               /* sleep out */
    lcd_cmd(0x29); sleep_ms(20);                                /* display on */
}

static uint8_t pal_rgb[16][3];
static int win_next = -1;          /* next row the open RAM window expects */
static uint8_t line_buf[SCR_W * 3];

static void lcd_window(int y0) {
    if (win_next >= 0) { gpio_put(LCD_CS, 1); }
    uint8_t ca[4] = { 0, 0, (SCR_W - 1) >> 8, (SCR_W - 1) & 0xFF };
    uint8_t ra[4] = { y0 >> 8, y0 & 0xFF, (SCR_H - 1) >> 8, (SCR_H - 1) & 0xFF };
    lcd_cmdv(0x2A, ca, 4);
    lcd_cmdv(0x2B, ra, 4);
    /* RAM write: keep chip-select low while the rows stream */
    uint8_t c = 0x2C;
    gpio_put(LCD_CS, 0); gpio_put(LCD_DC, 0);
    spi_write_blocking(LCD_SPI, &c, 1);
    gpio_put(LCD_DC, 1);
    win_next = y0;
}

void plat_lcd_row(int y, const uint8_t *row4) {
    if (y != win_next) lcd_window(y);
    uint8_t *p = line_buf;
    for (int i = 0; i < SCR_W / 2; i++) {
        const uint8_t *a = pal_rgb[row4[i] >> 4], *b = pal_rgb[row4[i] & 15];
        *p++ = a[0]; *p++ = a[1]; *p++ = a[2];
        *p++ = b[0]; *p++ = b[1]; *p++ = b[2];
    }
    spi_write_blocking(LCD_SPI, line_buf, sizeof line_buf);
    win_next = y + 1;
}

void plat_lcd_done(void) {
    if (win_next >= 0) gpio_put(LCD_CS, 1);
    win_next = -1;
}

/* ---------------- keyboard & battery (I2C south bridge) ---------------- */
#define KBD_I2C   i2c1
#define KBD_SDA   6
#define KBD_SCL   7
#define KBD_ADDR  0x1F
#define KBD_HZ    10000
#define REG_FIFO  0x09
#define REG_BAT   0x0B

static int bat_pct = -1;
static int kq[32], kq_h, kq_t;
static uint8_t pending_reg;        /* register asked for, 0 = idle */
static uint32_t pending_at, next_poll, next_bat;
static int ctrl_held;

static void kbd_init(void) {
    i2c_init(KBD_I2C, KBD_HZ);
    gpio_set_function(KBD_SDA, GPIO_FUNC_I2C);
    gpio_set_function(KBD_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(KBD_SDA);
    gpio_pull_up(KBD_SCL);
}

/* split each transaction in two so the game never stalls waiting */
static void kbd_service(void) {
    uint32_t now = plat_ms();
    if (!pending_reg) {
        if ((int32_t)(now - next_poll) < 0) return;
        uint8_t reg = REG_FIFO;
        if ((int32_t)(now - next_bat) >= 0) { reg = REG_BAT; next_bat = now + 30000; }
        if (i2c_write_timeout_us(KBD_I2C, KBD_ADDR, &reg, 1, false, 20000) != 1) { next_poll = now + 100; return; }
        pending_reg = reg; pending_at = now;
        return;
    }
    if (now - pending_at < 6) return;
    uint8_t b[2] = { 0, 0 };
    int r = i2c_read_timeout_us(KBD_I2C, KBD_ADDR, b, 2, false, 20000);
    uint8_t reg = pending_reg;
    pending_reg = 0;
    next_poll = now + 4;
    if (r != 2) { next_poll = now + 100; return; }
    if (reg == REG_BAT) { bat_pct = b[1] & 0x7F; return; }
    uint8_t state = b[0], key = b[1];
    if (!state && !key) { next_poll = now + 15; return; }   /* FIFO empty */
    if (key == 0xA5) { ctrl_held = state != 3; return; }    /* Ctrl */
    if (state == 1 || state == 2) {                          /* pressed / held (repeat) */
        if (state == 2 && !(key >= 0xB4 && key <= 0xB7)) return;  /* only arrows repeat */
        int k = key;
        if (k == 0x0D) k = K_ENTER;
        if (ctrl_held && k >= 'a' && k <= 'z') k = k - 'a' + 1;
        int nt = (kq_t + 1) & 31;
        if (nt != kq_h) { kq[kq_t] = k; kq_t = nt; }
    }
}

int plat_key(void) {
    kbd_service();
    if (kq_h == kq_t) return -1;
    int k = kq[kq_h]; kq_h = (kq_h + 1) & 31;
    return k;
}

int plat_battery(void) { return bat_pct; }
uint32_t plat_ms(void) { return to_ms_since_boot(get_absolute_time()); }
void plat_idle(void) { sleep_ms(4); }

/* ---------------- save slots in flash ---------------- */
#define NSLOTS     4
#define SLOT_BYTES (((sizeof(Game) + FLASH_SECTOR_SIZE - 1) / FLASH_SECTOR_SIZE) * FLASH_SECTOR_SIZE)
#define SAVE_BASE  (PICO_FLASH_SIZE_BYTES - NSLOTS * SLOT_BYTES)

int plat_store_slots(void) { return NSLOTS; }

typedef struct { uint32_t off; const uint8_t *src; uint32_t len; } FlashJob;
static uint8_t page[FLASH_PAGE_SIZE];

static void flash_job(void *p) {
    FlashJob *j = p;
    flash_range_erase(j->off, SLOT_BYTES);
    uint32_t full = j->len / FLASH_PAGE_SIZE * FLASH_PAGE_SIZE;
    if (full) flash_range_program(j->off, j->src, full);
    if (j->len > full) {
        memset(page, 0xFF, sizeof page);
        memcpy(page, j->src + full, j->len - full);
        flash_range_program(j->off + full, page, FLASH_PAGE_SIZE);
    }
}

int plat_store_write(int slot, const void *data, uint32_t len) {
    if (slot < 0 || slot >= NSLOTS || len > SLOT_BYTES) return -1;
    FlashJob j = { SAVE_BASE + slot * SLOT_BYTES, data, len };
    return flash_safe_execute(flash_job, &j, 2000) == PICO_OK ? 1 : -1;
}

int plat_store_read(int slot, void *data, uint32_t len) {
    if (slot < 0 || slot >= NSLOTS || len > SLOT_BYTES) return 0;
    memcpy(data, (const void *)(XIP_BASE + SAVE_BASE + slot * SLOT_BYTES), len);
    return 1;
}

/* ---------------- main ---------------- */
static void led_init(void) {
#ifdef PICO_DEFAULT_LED_PIN
    gpio_init(PICO_DEFAULT_LED_PIN); gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
#endif
}
static void led(int on) {
#ifdef PICO_DEFAULT_LED_PIN
    gpio_put(PICO_DEFAULT_LED_PIN, on);
#endif
}

#ifdef PICOMARKET_DIAG
/* Hardware check. Each step writes what it is about to do, so if it stops
 * the last line on screen names the step that hung. */
static int drow = 1;
static void step(const char *t) {
    gfx_text(1, drow++, t, C_FG, C_BG);
    gfx_flush(0);
}
static void wait_busy(int ms) { busy_wait_us_32((uint32_t)ms * 1000u); }

int main(void) {
    for (int i = 0; i < 16; i++) {
        pal_rgb[i][0] = PALETTE[i] >> 16; pal_rgb[i][1] = PALETTE[i] >> 8; pal_rgb[i][2] = PALETTE[i];
    }
    led_init();
    for (int i = 0; i < 3; i++) { led(1); wait_busy(150); led(0); wait_busy(150); }
    lcd_init();
    gfx_clear(C_DN); gfx_flush(1);           /* red */
    wait_busy(500);
    gfx_clear(C_UP); gfx_flush(1);           /* green */
    wait_busy(500);
    gfx_clear(C_BG); gfx_flush(1);
    step("1 screen redraw OK");
    step("2 busy-wait 500ms...");
    wait_busy(500);
    step("  ok");
    step("3 sleep_ms 500ms...");
    sleep_ms(500);
    step("  ok");
    step("4 keyboard I2C init...");
    kbd_init();
    step("  ok");
    step("5 reading keyboard...");
    for (int i = 0; i < 200; i++) { plat_key(); busy_wait_us_32(1000); }
    step("  ok");
    step("6 printf with decimals...");
    gfx_textf(3, drow++, C_FG, C_BG, "%.2f %.4f", 3.14159, 0.5f);
    step("  ok");
    step("7 flash read...");
    int32_t d; double e; uint32_t sd;
    gfx_textf(3, drow++, C_FG, C_BG, "autosave %s", slot_info(0, &d, &e, &sd) ? "found" : "empty");
    step("  ok");
    step("8 building a test world...");
    NewGameOpts o = { 1, 100000, 24, 10, 24 };
    world_new(&o);
    step("  ok");
    step("9 simulating 7 hours...");
    for (int i = 0; i < 7; i++) sim_tick();
    step("  ok");
    step("ALL OK. Press keys (codes below):");
    int n = 0;
    for (;;) {
        int k = plat_key();
        if (k >= 0) {
            gfx_rows(22, 3, C_BG);
            gfx_textf(1, 22, C_UP, -1, "key 0x%02X %c   count %d", k, k >= 32 && k < 127 ? k : ' ', ++n);
            gfx_textf(1, 23, C_DIM, -1, "battery %d%%", plat_battery());
            gfx_flush(0);
        }
        led((plat_ms() / 500) & 1);
        busy_wait_us_32(2000);
    }
}
#else
/* If anything crashes, paint a report instead of leaving a dead screen. */
static volatile const char *boot_stage = "start";

void __attribute__((used)) fault_report(uint32_t *sp, uint32_t kind) {
    gfx_clear(C_DNBG);
    gfx_text(1, 1, kind ? "PicoMarket PANIC" : "PicoMarket CRASHED (hard fault)", C_FG, -1);
    gfx_textf(1, 3, C_HI, -1, "stage: %s", (const char *)boot_stage);
    if (sp) {
        gfx_textf(1, 4, C_FG, -1, "pc %08lx  lr %08lx", (unsigned long)sp[6], (unsigned long)sp[5]);
        gfx_textf(1, 5, C_FG, -1, "sp %08lx", (unsigned long)(uintptr_t)sp);
    }
    gfx_text(1, 7, "Please send a photo of this screen.", C_DIM, -1);
    win_next = -1;
    gpio_put(LCD_CS, 1);
    gfx_flush(1);
    for (;;) { led(1); busy_wait_us_32(80000); led(0); busy_wait_us_32(80000); }
}

void __attribute__((naked)) isr_hardfault(void) {
    __asm volatile(
        "movs r1, #0\n"
        "mov r0, lr\n"
        "movs r2, #4\n"
        "tst r0, r2\n"
        "beq 1f\n"
        "mrs r0, psp\n"
        "b fault_report\n"
        "1: mrs r0, msp\n"
        "b fault_report\n");
}

static void stage(const char *s, int row) {
    boot_stage = s;
    gfx_text(1, row, s, C_FG, -1);
    gfx_flush(0);
}

int main(void) {
    for (int i = 0; i < 16; i++) {
        pal_rgb[i][0] = PALETTE[i] >> 16; pal_rgb[i][1] = PALETTE[i] >> 8; pal_rgb[i][2] = PALETTE[i];
    }
    /* same order as the hardware check, which is known to work */
    lcd_init();
    gfx_clear(C_BG);
    /* boot counter survives a reset but not a power cycle: shows reboot loops */
    if (watchdog_hw->scratch[1] != 0x504D4B54u) { watchdog_hw->scratch[1] = 0x504D4B54u; watchdog_hw->scratch[0] = 0; }
    uint32_t boots = ++watchdog_hw->scratch[0];
    gfx_text(1, 1, "PicoMarket starting", C_HI, -1);
    gfx_textf(1, 2, C_DIM, -1, "boot #%lu  build 6", (unsigned long)boots);
    gfx_flush(1);
    for (int i = 1; i <= 5; i++) {               /* proves the CPU keeps running */
        gfx_textf(30, 2, C_UP, C_BG, "alive %d", i);
        gfx_flush(0);
        busy_wait_us_32(150000);
    }
    stage("keyboard", 3);
    kbd_init();
    stage("save slots", 4);
    ui_init();
    stage("first frame", 5);
    boot_stage = "running";
    for (;;) ui_frame();
}
#endif
