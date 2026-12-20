#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { MAP_HD_WIDTH=880, MAP_HD_HEIGHT=416 };
typedef struct {
    bool hd;
    uint8_t id;
    uint16_t x,y;
    uint8_t radius;
} map_info_t;

static inline bool map_pin_valid(map_info_t pin)
{
    return pin.id && pin.x<MAP_HD_WIDTH && pin.y<MAP_HD_HEIGHT &&
           pin.radius>=1 && pin.radius<=96;
}
