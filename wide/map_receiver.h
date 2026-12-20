#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "host/ble_hs.h"
#ifdef EX30_HD_MAP
#include "map_info.h"
map_info_t wide_map_last_info(void);
#endif

void wide_map_init(void);
void wide_map_clear(void);
int wide_map_write(struct os_mbuf *message);
const uint16_t *wide_map_read(bool day, unsigned *age_seconds, uint32_t *revision, bool *disabled);
