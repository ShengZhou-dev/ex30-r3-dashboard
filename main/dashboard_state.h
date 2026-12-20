#pragma once

#include "dashboard.h"
#include "gps_receiver.h"

dashboard_state_t dashboard_state(gps_receiver_state_t input, bool day, int64_t now);
bool dashboard_state_equal(dashboard_state_t left, dashboard_state_t right);
