#pragma once

#include "speed_history.h"

enum { WIDE_WIDTH = 1280, WIDE_HEIGHT = 400, MAP_WIDTH = 640, MAP_HEIGHT = 304 };

/* Landscape, row-major, native RGB565. Map pixels contain the whole snapshot. */
void wide_render(uint16_t *frame, dashboard_state_t state, const uint16_t *map, unsigned age_seconds, bool map_disabled,
                 const speed_history_t *history);
