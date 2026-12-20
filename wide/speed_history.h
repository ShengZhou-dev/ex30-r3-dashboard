#pragma once

#include "dashboard.h"

enum { HISTORY_SECONDS = 60, HISTORY_MISSING = UINT16_MAX };
typedef struct {
    uint16_t speed[HISTORY_SECONDS];
    int64_t second;
    bool started;
} speed_history_t;

/* Sample measured speed once per monotonic second. Missing samples break the line. */
bool speed_history_update(speed_history_t *history, dashboard_state_t state, int64_t second);
