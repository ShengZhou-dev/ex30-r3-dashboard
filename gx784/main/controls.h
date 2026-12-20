#pragma once
#include "render.h"
#include "remote.h"
#define GX_FIRST_PAGE DRIVE
#define GX_CLOCKWISE false

typedef struct {
    bool armed, raw, down, held, pending;
    int64_t changed, pressed, released;
} gx_key_t;

// Debounce the single BOOT key after the firmware has started.
action_t gx_key_update(gx_key_t *key,bool down,int64_t now);
bool gx_page_update(cluster_t *ui,action_t action);
uint8_t gx_apply(cluster_t *ui,gx_command_t command);
gx_status_t gx_snapshot(const cluster_t *ui,uint16_t sequence,uint8_t result);
void gx_rotate(const uint16_t *src,uint16_t *dst,bool clockwise,unsigned percent);
