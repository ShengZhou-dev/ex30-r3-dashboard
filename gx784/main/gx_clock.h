#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Local wall seconds since 1970, not UTC. The phone also applies DST.
// The board receives no coordinates. Repeat the last solar times while powered.
enum { GX_CLOCK_SIZE=12 };
typedef struct {
    uint32_t seconds;
    uint16_t sunrise, sunset;
    uint8_t mode; // 0 night, 1 day, 2 solar, 3 keep current theme
    int64_t at_us;
} gx_clock_t;
static inline bool gx_parse_clock(const uint8_t *p,size_t size,int64_t now,gx_clock_t *out)
{
    if (size!=GX_CLOCK_SIZE || p[0]!=0x43 || p[1]!=1 || p[2]>3 || p[3]) return false;
    uint32_t seconds=p[4]|((uint32_t)p[5]<<8)|((uint32_t)p[6]<<16)|((uint32_t)p[7]<<24);
    uint16_t rise=p[8]|(p[9]<<8),set=p[10]|(p[11]<<8);
    if (seconds<1577836800U || seconds>=4102444800U || rise>=1440 || set>=1440 ||
        (p[2]==2 ? rise==set : (rise || set))) return false;
    *out=(gx_clock_t){seconds,rise,set,p[2],now};
    return true;
}
static inline uint32_t gx_local_minute(gx_clock_t clock,int64_t now)
{
    if (!clock.seconds || now<clock.at_us) return 0;
    return (clock.seconds+(uint64_t)(now-clock.at_us)/1000000)/60;
}
static inline bool gx_daylight(gx_clock_t clock,uint32_t minute,bool previous)
{
    if (!minute || clock.mode==3) return previous;
    if (clock.mode<2) return clock.mode==1;
    unsigned m=minute%1440;
    return clock.sunrise<clock.sunset ? m>=clock.sunrise && m<clock.sunset :
                                        m>=clock.sunrise || m<clock.sunset;
}
bool gx_take_clock(gx_clock_t *clock);
