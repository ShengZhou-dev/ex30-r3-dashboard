#pragma once
#include <stdbool.h>
#include <stdint.h>

// The only externally supplied parameter is start/stop. No raw data in the report.
enum { TR_IDLE, TR_PREPARE, TR_LISTEN, TR_STOPPING, TR_COMPLETE, TR_CANCELLED,
       TR_UNSUPPORTED, TR_FULL, TR_LOST, TR_ERROR, TR_MOVING, TR_NO_PROMPT };
enum { TR_DURATION_MS=30000, TR_REPORT_SIZE=10 };
typedef struct {
    uint8_t phase, elapsed, distinct, rejected, step, outcome;
    uint16_t bins[3];
    uint32_t ids[255];
    int64_t start, limit;
    char line[48];
    unsigned used;
    bool overflow, pending, ok, stopped, cancel;
} traffic_t;
static inline bool traffic_active(const traffic_t *t)
{
    return t->phase>=TR_PREPARE && t->phase<=TR_STOPPING;
}
void traffic_begin(traffic_t *t);
void traffic_finish(traffic_t *t,uint8_t reason);
void traffic_feed(traffic_t *t,char c,int64_t now);
const char *traffic_step(traffic_t *t,int64_t now);
void traffic_report(const traffic_t *t,uint8_t out[TR_REPORT_SIZE]);
