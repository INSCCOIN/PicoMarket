/* Part of the frame as a PNG file: an 8-bit palette image (the theme's 16
 * colours), each pixel scaled up, in stored (uncompressed) deflate blocks.
 * Small and dependency-free; the files are a few megabytes at most. */
#include <string.h>
#include <stdint.h>
#include "gfx.h"
#include "platform.h"

static uint32_t crc_t[256];
static void crc_init(void) {
    if (crc_t[1]) return;
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_t[n] = c;
    }
}
static uint32_t crc_upd(uint32_t c, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) c = crc_t[(c ^ p[i]) & 255] ^ (c >> 8);
    return c;
}

static void *pf; static int pf_ok;
static uint32_t ccrc;            /* the open chunk's CRC */
static uint32_t ad_a, ad_b;      /* the zlib stream's Adler-32 */
static void put(const void *p, size_t n) { if (pf_ok && plat_fwrite(pf, p, (int)n) != (int)n) pf_ok = 0; }
static void be32(uint8_t *b, uint32_t v) { b[0] = v >> 24; b[1] = v >> 16; b[2] = v >> 8; b[3] = v; }
static void chunk_begin(const char *type, uint32_t len) {
    uint8_t b[8]; be32(b, len); memcpy(b + 4, type, 4);
    put(b, 8); ccrc = crc_upd(0xFFFFFFFFu, b + 4, 4);
}
static void chunk_data(const void *p, size_t n) { put(p, n); ccrc = crc_upd(ccrc, p, n); }
static void chunk_end(void) { uint8_t b[4]; be32(b, ccrc ^ 0xFFFFFFFFu); put(b, 4); }

int gfx_png(const char *name, int x0, int y0, int w, int h, int sc) {
    if (w <= 0 || h <= 0 || sc < 1) return 0;
    crc_init();
    pf = plat_fopen(name, 1);
    if (!pf) return 0;
    pf_ok = 1;
    static const uint8_t sig[8] = { 137, 'P', 'N', 'G', 13, 10, 26, 10 };
    put(sig, 8);
    uint32_t W = (uint32_t)w * sc, H = (uint32_t)h * sc;
    uint8_t ih[13]; be32(ih, W); be32(ih + 4, H); ih[8] = 8; ih[9] = 3; ih[10] = ih[11] = ih[12] = 0;
    chunk_begin("IHDR", 13); chunk_data(ih, 13); chunk_end();
    uint8_t pl[48];
    for (int i = 0; i < 16; i++) { pl[i * 3] = PALETTE[i] >> 16; pl[i * 3 + 1] = PALETTE[i] >> 8; pl[i * 3 + 2] = PALETTE[i]; }
    chunk_begin("PLTE", 48); chunk_data(pl, 48); chunk_end();

    /* the image data: zlib header, stored blocks of whole rows, Adler-32 */
    uint32_t rowlen = 1 + W, total = rowlen * H;
    uint32_t nblk = (total + 65534) / 65535;
    uint32_t idat = 2 + total + nblk * 5 + 4;
    chunk_begin("IDAT", idat);
    static const uint8_t zh[2] = { 0x78, 0x01 };
    chunk_data(zh, 2);
    ad_a = 1; ad_b = 0;
    static uint8_t row[1 + SCR_MAX_W * 4];
    uint32_t left_in_blk = 0, written = 0;
    for (uint32_t yy = 0; yy < H; yy++) {
        int sy = y0 + (int)(yy / sc);
        row[0] = 0;   /* no filter */
        for (uint32_t xx = 0; xx < W; xx++) row[1 + xx] = (uint8_t)gfx_get(x0 + (int)(xx / sc), sy);
        for (uint32_t i = 0; i < rowlen; i++) { ad_a = (ad_a + row[i]) % 65521; ad_b = (ad_b + ad_a) % 65521; }
        uint32_t at = 0;
        while (at < rowlen) {
            if (!left_in_blk) {
                uint32_t len = total - written < 65535 ? total - written : 65535;
                uint8_t bh[5] = { (uint8_t)(written + len >= total), (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)~len, (uint8_t)(~len >> 8) };
                chunk_data(bh, 5);
                left_in_blk = len;
            }
            uint32_t n = rowlen - at < left_in_blk ? rowlen - at : left_in_blk;
            chunk_data(row + at, n);
            at += n; left_in_blk -= n; written += n;
        }
    }
    uint8_t ad[4]; be32(ad, (ad_b << 16) | ad_a);
    chunk_data(ad, 4);
    chunk_end();
    chunk_begin("IEND", 0); chunk_end();
    int ok = plat_fclose(pf) && pf_ok;
    pf = NULL;
    return ok;
}
