/* Save slots: the whole Game struct, guarded by magic, version and checksum. */
#include <string.h>
#include "game.h"
#include "platform.h"

uint32_t game_checksum(void) {
    uint32_t saved = G.checksum, h = 2166136261u;
    G.checksum = 0;
    const uint8_t *p = (const uint8_t *)&G;
    for (size_t i = 0; i < sizeof G; i++) { h ^= p[i]; h *= 16777619u; }
    G.checksum = saved;
    return h;
}

int save_game(int slot) {
    G.magic = GAME_MAGIC; G.version = GAME_VERSION; G.size = sizeof G;
    G.hdr_eq = equity_of(0);
    G.checksum = game_checksum();
    return plat_store_write(slot, &G, sizeof G);
}

static uint8_t hdr_buf[offsetof(Game, m)];
#define HDR(field, var) memcpy(&(var), hdr_buf + offsetof(Game, field), sizeof(var))

int slot_info(int slot, int32_t *day, double *eq, uint32_t *seed) {
    if (plat_store_read(slot, hdr_buf, sizeof hdr_buf) <= 0) return 0;
    uint32_t magic, version, size;
    HDR(magic, magic); HDR(version, version); HDR(size, size);
    if (magic != GAME_MAGIC || version != GAME_VERSION || size != sizeof(Game)) return 0;
    HDR(day, *day); HDR(seed, *seed); HDR(hdr_eq, *eq);
    return 1;
}

int load_game(int slot) {
    int32_t d; double e; uint32_t s;
    if (!slot_info(slot, &d, &e, &s)) return 0;
    if (plat_store_read(slot, &G, sizeof G) <= 0) return 0;
    if (G.checksum != game_checksum() || G.magic != GAME_MAGIC) return -1;
    return 1;
}
