#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// R3 v1. Only absolute targets are accepted. No BLE/OBD payload forwarding.
enum { GX_PAGE=1, GX_LEVEL=2, GX_ADAPTER=3, GX_VIEW=4, GX_TRAFFIC=5, GX_COMMAND_SIZE=6, GX_STATUS_SIZE=9 };
enum { GX_OK=0, GX_NEEDS_STOP=1, GX_UNAVAILABLE=2 };
typedef struct { uint8_t operation,value; uint16_t sequence; } gx_command_t;
typedef struct { uint8_t page,brightness,link,parked; uint16_t sequence; uint8_t result,angle; } gx_status_t;

static inline bool gx_parse(const uint8_t *p,size_t n,gx_command_t *out)
{
    if (n!=GX_COMMAND_SIZE || p[0]!=0x52 || p[1]!=1 || !(p[4]|p[5])) return false;
    switch (p[2]) {
        case GX_PAGE: if (p[3]>3) return false; break;
        case GX_LEVEL: if (!p[3] || p[3]>100 || p[3]%25) return false; break;
        case GX_TRAFFIC: case GX_VIEW: case GX_ADAPTER: if (p[3]>1) return false; break;
        default: return false;
    }
    *out=(gx_command_t){p[2],p[3],p[4]|(uint16_t)p[5]<<8};
    return true;
}

static inline void gx_encode(gx_status_t status,uint8_t *p)
{
    p[0]=0x52; p[1]=1; p[2]=status.page; p[3]=status.brightness; p[4]=status.link;
    p[5]=status.parked; p[6]=(uint8_t)status.sequence; p[7]=status.sequence>>8; p[8]=status.result;
}

// Accessed by the display task. The BLE task owns the protected mailbox.
bool gx_remote_take(gx_command_t *command);
void gx_remote_publish(gx_status_t status);
