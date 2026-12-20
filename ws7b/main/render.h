#pragma once
#include "vehicle.h"
#include "speed_history.h"
#include "map_info.h"
#ifdef EX30_GX784
enum { WIDTH=1280, HEIGHT=400 };
#else
enum { WIDTH=1024, HEIGHT=600 };
#endif
typedef enum { DRIVE, MAP, HISTORY } page_t;
typedef struct {
    dashboard_state_t phone;
    vehicle_t car;
    link_t link;
    link_info_t info;
    page_t page;
    unsigned brightness;
    const uint16_t *map;
    map_info_t position;
    unsigned age;
    bool disabled, fit, energy;
#ifdef EX30_GX784
    bool angle;
    uint32_t local_minute;
    // A bit may only be set by a validated, fresh door reading. Zero draws no warning.
    uint8_t open_doors;
#endif
} cluster_t;
typedef enum { NONE, CONNECT, DIM, THEME, FIT, ENERGY, TAB_DRIVE, TAB_MAP, TAB_HISTORY, NEXT_PAGE } action_t;
int power_pixels(float kw);
action_t hit(int x,int y);
void render(uint16_t *frame,const cluster_t *ui,const speed_history_t *history);
