#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { GPS_PACKET_SIZE = 6, GPS_SPEED_LIMIT_CMS = 10000, GPS_COURSE_MIN_CMS = 200 };

typedef struct {
    uint16_t speed_cms;
    uint16_t course_tenths;
    bool speed_valid;
    bool course_valid;
    bool estimated;
} gps_sample_t;

bool gps_packet_parse(const uint8_t *bytes, size_t length, gps_sample_t *sample);
bool gps_theme_parse(const uint8_t *bytes, size_t length, bool *day);
