#pragma once
#include <stdint.h>
int  sd_init(void);
void sd_deinit(void);
int  sd_ready(void);
int  sd_is_hc(void);
uint32_t sd_sectors(void);
int  sd_read_blocks(uint32_t lba, uint8_t *buf, int n);
int  sd_write_blocks(uint32_t lba, const uint8_t *buf, int n);
int  sd_sync(void);
