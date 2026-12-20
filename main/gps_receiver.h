#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "gps_packet.h"

typedef struct {
    gps_sample_t sample;
    int64_t received_us;
    int64_t last_measured_us;
    uint32_t passkey;
    uint32_t theme_revision;
    bool connected;
    bool authorized;
    bool passkey_visible;
    bool day_requested;
} gps_receiver_state_t;

esp_err_t gps_receiver_start(void);
gps_receiver_state_t gps_receiver_read(void);
