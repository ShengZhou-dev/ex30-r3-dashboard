#include "gps_packet.h"

enum { GPS_VERSION = 1, ESTIMATE_VERSION = 2, THEME_MESSAGE = 0x54, THEME_VERSION = 1 };
enum { SPEED_VALID = 1, COURSE_VALID = 2, ESTIMATED = 4 };

bool gps_packet_parse(const uint8_t *bytes, size_t length, gps_sample_t *sample)
{
    if (length != GPS_PACKET_SIZE) {
        return false;
    }
    const bool estimated = bytes[0] == ESTIMATE_VERSION;
    if (estimated ? bytes[1] != (SPEED_VALID | ESTIMATED)
                  : bytes[0] != GPS_VERSION || (bytes[1] & ~(SPEED_VALID | COURSE_VALID))) {
        return false;
    }

    const gps_sample_t parsed = {
        .speed_cms = bytes[2] | (uint16_t)bytes[3] << 8,
        .course_tenths = bytes[4] | (uint16_t)bytes[5] << 8,
        .speed_valid = (bytes[1] & SPEED_VALID) != 0,
        .course_valid = (bytes[1] & COURSE_VALID) != 0,
        .estimated = estimated,
    };
    if (parsed.speed_cms > GPS_SPEED_LIMIT_CMS ||
        (!parsed.speed_valid && parsed.speed_cms != 0) ||
        (!parsed.course_valid && parsed.course_tenths != 0) ||
        (parsed.course_valid && (!parsed.speed_valid || parsed.speed_cms < GPS_COURSE_MIN_CMS ||
                                 parsed.course_tenths >= 3600))) {
        return false;
    }
    *sample = parsed;
    return true;
}

bool gps_theme_parse(const uint8_t *bytes, size_t length, bool *day)
{
    if (length != GPS_PACKET_SIZE || bytes[0] != THEME_MESSAGE || bytes[1] != THEME_VERSION ||
        bytes[2] > 1 || bytes[3] != 0 || bytes[4] != 0 || bytes[5] != 0) {
        return false;
    }
    *day = bytes[2] == 1;
    return true;
}
