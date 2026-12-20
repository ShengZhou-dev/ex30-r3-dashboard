#include "controls.h"

action_t gx_key_update(gx_key_t *k,bool down,int64_t now)
{
    enum { DEBOUNCE=30, DOUBLE=350, HOLD=1200 };
    if (k->raw!=down) { k->raw=down; k->changed=now; }
    // A key held across reset must not start a connection.
    if (!k->armed) {
        if (!down && now-k->changed>=DEBOUNCE) k->armed=true;
        return NONE;
    }
    if (down!=k->down && now-k->changed>=DEBOUNCE) {
        k->down=down;
        if (down) { k->pressed=now; k->held=false; }
        else if (!k->held) {
            if (k->pending) { k->pending=false; return DIM; }
            k->pending=true;
            k->released=now;
        }
    }
    if (k->down && down && !k->held && now-k->pressed>=HOLD) {
        k->pending=false;
        k->held=true;
        return CONNECT;
    }
    if (!down && !k->down && k->pending && now-k->released>=DOUBLE) {
        k->pending=false;
        return NEXT_PAGE;
    }
    return NONE;
}

static bool stationary(const cluster_t *ui)
{
    return ui->car.at[CAR_SPEED] && ui->car.value[CAR_SPEED]==0;
}

gx_status_t gx_snapshot(const cluster_t *ui,uint16_t sequence,uint8_t result)
{
    return (gx_status_t){ui->energy?3:ui->page,ui->brightness,ui->link,stationary(ui),sequence,result,ui->angle};
}

uint8_t gx_apply(cluster_t *ui,gx_command_t command)
{
    if (ui->phone.status==DISPLAY_PAIRING || ui->phone.status==DISPLAY_NO_PHONE)
        return GX_UNAVAILABLE;
    switch (command.operation) {
    case GX_PAGE:
        if (command.value==3 && !stationary(ui)) return GX_NEEDS_STOP;
        ui->energy=command.value==3;
        ui->page=ui->energy?HISTORY:(page_t)command.value;
        break;
    case GX_VIEW:
        ui->angle=command.value;
        ui->energy=false;
        ui->page=DRIVE;
        break;
    case GX_LEVEL:
        ui->brightness=command.value;
        break;
    case GX_TRAFFIC:
        if (command.value && (ui->link!=LIVE || !stationary(ui))) return GX_NEEDS_STOP;
        if (command.value && ui->energy) { ui->energy=false; ui->page=GX_FIRST_PAGE; }
        break;
    case GX_ADAPTER:
        if (ui->link<IDLE) return GX_UNAVAILABLE;
        if (ui->energy) { ui->energy=false; ui->page=GX_FIRST_PAGE; }
        break;
    default: return GX_UNAVAILABLE;
    }
    return GX_OK;
}

bool gx_page_update(cluster_t *ui,action_t action)
{
    bool parked=stationary(ui);
    if (ui->energy && (!parked || ui->phone.status==DISPLAY_PAIRING || action==CONNECT)) {
        ui->energy=false;
        ui->page=GX_FIRST_PAGE;
        return true;
    }
    if (action!=NEXT_PAGE || ui->phone.status==DISPLAY_PAIRING) return false;
    if (ui->energy) { ui->energy=false; ui->page=GX_FIRST_PAGE; }
    else if (ui->page==DRIVE) ui->page=MAP;
    else if (ui->page==MAP) ui->page=HISTORY;
    else if (parked) ui->energy=true;
    else ui->page=GX_FIRST_PAGE;
    return true;
}

// Tiled transpose into an idle DPI buffer. Leave the R3's backlight enable
// pin alone. Attenuate each RGB565 channel separately at the selected level.
void gx_rotate(const uint16_t *src,uint16_t *dst,bool clockwise,unsigned percent)
{
    const unsigned k=percent/25;
    for (int y0=0;y0<HEIGHT;y0+=16) {
        for (int x=0;x<WIDTH;x++) {
            int row=clockwise?x:WIDTH-1-x;
            for (int y=y0;y<y0+16;y++) {
                unsigned c=src[y*WIDTH+x];
                if (k<4) c=((((c&0xf81f)*k)>>2)&0xf81f) | ((((c&0x07e0)*k)>>2)&0x07e0);
                dst[row*HEIGHT+(clockwise?HEIGHT-1-y:y)]=c;
            }
        }
    }
}
