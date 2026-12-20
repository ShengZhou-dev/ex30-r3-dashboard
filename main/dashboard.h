#pragma once

#include <stdbool.h>
#include <stdint.h>

enum { PANEL_WIDTH = 320, PANEL_HEIGHT = 820 };

typedef enum {
    DISPLAY_NO_PHONE,
    DISPLAY_PAIRING,
    DISPLAY_WAIT_FIX,
    DISPLAY_STALE,
    DISPLAY_TRACKING,
    DISPLAY_ESTIMATE,
    DISPLAY_STATUS_COUNT,
} display_status_t;

typedef struct {
    display_status_t status;
    uint32_t passkey;
    uint16_t speed_kmh;
    uint16_t course_tenths;
    bool passkey_visible;
    bool speed_valid;
    bool course_valid;
    bool day;
} dashboard_state_t;

void dashboard_render(uint16_t *portrait_frame, dashboard_state_t state);
