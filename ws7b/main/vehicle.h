#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "dashboard.h"

typedef enum { CAR_SPEED, SOC, VOLTS, AMPS, TEMP, ODO, KW, BMS_SOC, KWH_100KM, METRIC_COUNT } metric_t;
enum { CONSUMPTION_MIN_KMH=5 };
typedef struct {
    int64_t at[METRIC_COUNT];  // monotonic milliseconds, zero means unavailable
    float value[METRIC_COUNT];
} vehicle_t;
typedef enum { RADIO_START, RADIO_FAIL, IDLE, SCANNING, LINKING, SETUP, LIVE,
               NOT_FOUND, LOST, NO_DATA, BAD_ADAPTER } link_t;
typedef struct {
    const char *progress; // static label during SETUP
    char fault[96];       // last failure, retained until manual retry
} link_info_t;
typedef struct {
    vehicle_t data;
    uint8_t step, cycle, misses;
    char line[96];
    unsigned used;
    float pending_volts;
    int64_t voltage_at;
    bool overflow, accepted, waiting, speed_in_cycle;
} elm_t;
typedef enum { MORE, PROMPT, REJECT, UNAVAILABLE } result_t;

const char *elm_request(elm_t *elm);
result_t elm_feed(elm_t *elm, char c, int64_t now);
void vehicle_expire(vehicle_t *car,int64_t now);
// Prefer the dashboard percentage, otherwise expose the distinct BMS reading.
metric_t vehicle_charge(const vehicle_t *car);
dashboard_state_t select_speed(dashboard_state_t gps,const vehicle_t *car);
