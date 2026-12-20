#include "dashboard_state.h"

enum { GPS_TIMEOUT_US = 3500000, ESTIMATE_TIMEOUT_US = 900000, ESTIMATE_ANCHOR_US = 5000000 };

dashboard_state_t dashboard_state(gps_receiver_state_t input, bool day, int64_t now)
{
    dashboard_state_t state = {.day = day, .status = DISPLAY_NO_PHONE};

    if (!input.connected) {
        return state;
    }
    if (!input.authorized) {
        state.status = DISPLAY_PAIRING;
        state.passkey = input.passkey;
        state.passkey_visible = input.passkey_visible;
        return state;
    }
    if (input.received_us == 0) {
        state.status = DISPLAY_WAIT_FIX;
        return state;
    }

    const int64_t age = now - input.received_us;
    const bool estimate_expired = input.sample.estimated &&
        (age >= ESTIMATE_TIMEOUT_US || input.last_measured_us == 0 ||
         now - input.last_measured_us >= ESTIMATE_ANCHOR_US);
    if (age >= GPS_TIMEOUT_US || estimate_expired) {
        state.status = DISPLAY_STALE;
        return state;
    }

    state.speed_valid = input.sample.speed_valid;
    state.course_valid = input.sample.course_valid;
    state.speed_kmh = (input.sample.speed_cms * 36u + 500u) / 1000u;
    state.course_tenths = input.sample.course_tenths;
    if (!state.speed_valid) {
        state.status = DISPLAY_WAIT_FIX;
    } else {
        state.status = input.sample.estimated ? DISPLAY_ESTIMATE : DISPLAY_TRACKING;
    }
    return state;
}

bool dashboard_state_equal(dashboard_state_t left, dashboard_state_t right)
{
    return left.status == right.status && left.passkey == right.passkey &&
           left.speed_kmh == right.speed_kmh && left.course_tenths == right.course_tenths &&
           left.passkey_visible == right.passkey_visible && left.speed_valid == right.speed_valid &&
           left.course_valid == right.course_valid && left.day == right.day;
}
