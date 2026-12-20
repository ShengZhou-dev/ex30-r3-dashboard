#include "controls.h"
#include "wide_render.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t f[WIDTH*HEIGHT],native[WIDTH*HEIGHT],prev[WIDTH*HEIGHT],initial[WIDTH*HEIGHT];
static uint16_t hd[MAP_HD_WIDTH*MAP_HD_HEIGHT],old[MAP_WIDTH*MAP_HEIGHT];
static speed_history_t history;

static void verify_rotation(void)
{
    gx_rotate(f,native,GX_CLOCKWISE,100);
    for (int x=0;x<WIDTH;x++) for (int y=0;y<HEIGHT;y++)
        prev[x*HEIGHT+HEIGHT-1-y]=f[y*WIDTH+x];   // V0.4 scan order
    for (unsigned i=0;i<WIDTH*HEIGHT;i++) assert(native[i]==prev[WIDTH*HEIGHT-1-i]);
}

static void capture(const char *name,cluster_t ui)
{
    render(f,&ui,&history);
    verify_rotation();
    for(int y=0;y<HEIGHT;y++) {
        const uint16_t *row=f+y*WIDTH;
        for(int x=0;x<24;x++) assert(row[x]==row[0] && row[WIDTH-1-x]==row[0]);
    }
    const uint16_t *mid=f+(HEIGHT/2)*WIDTH;
    assert(mid[24]!=mid[0] && mid[WIDTH-1-24]!=mid[0]);
    char path[110];
    snprintf(path,sizeof path,".work/gx054-%s.rgb",name);
    FILE *out=fopen(path,"wb");
    assert(out && fwrite(f,sizeof f,1,out)==1);
    fclose(out);
}

static void fixed_units(cluster_t ui)
{
    // Same net power, different speed. The entire large reading and both
    // unit labels must be pixel-identical even when a speed sample expires.
    memcpy(initial,f,sizeof f);
    const int speeds[]={0,4,5,6,4,5,0,68,-1};
    for (unsigned i=0;i<sizeof speeds/sizeof *speeds;i++) {
        int speed=speeds[i];
        ui.car.at[CAR_SPEED]=speed<0?0:1;
        ui.car.value[CAR_SPEED]=speed;
        ui.car.at[KWH_100KM]=speed>=5;
        if (speed>=5) ui.car.value[KWH_100KM]=ui.car.value[KW]*100/speed;
        render(f,&ui,&history);
        for (int y=110;y<=225;y++) {
            int start=y<180?1000:1086;
            assert(!memcmp(f+y*WIDTH+start,initial+y*WIDTH+start,(1240-start)*sizeof(*f)));
        }
    }
    capture("expired",ui);
    ui.car.at[CAR_SPEED]=1;
    ui.car.value[CAR_SPEED]=0;
    ui.car.value[KW]=1.62f;
    ui.car.value[VOLTS]=394.51f;
    capture("slow",ui);
    ui.car=(vehicle_t){0};
    ui.link=SCANNING;
    ui.info.progress="Retrying MC+";
    capture("retry",ui);
    puts("R3 fixed kW and kWh/100 km rows across stops, 4/5 km/h crossings and OBD expiry OK");
}

static void keys(void)
{
    gx_key_t k={0};
    assert(gx_key_update(&k,true,0)==NONE);
    assert(gx_key_update(&k,true,1500)==NONE);
    assert(gx_key_update(&k,false,1600)==NONE);
    assert(gx_key_update(&k,false,1640)==NONE);
    assert(gx_key_update(&k,true,1700)==NONE);
    assert(gx_key_update(&k,false,1710)==NONE);
    assert(gx_key_update(&k,true,1750)==NONE);
    assert(gx_key_update(&k,true,1790)==NONE);
    assert(gx_key_update(&k,false,1900)==NONE);
    assert(gx_key_update(&k,false,1940)==NONE);
    assert(gx_key_update(&k,false,2300)==NEXT_PAGE);
    for (int t=2500;t<=2700;t+=200) {
        assert(gx_key_update(&k,true,t)==NONE);
        assert(gx_key_update(&k,true,t+40)==NONE);
        assert(gx_key_update(&k,false,t+80)==NONE);
        assert(gx_key_update(&k,false,t+120)==(t==2500?NONE:DIM));
    }
    assert(gx_key_update(&k,false,3200)==NONE);
    assert(gx_key_update(&k,true,3300)==NONE);
    assert(gx_key_update(&k,true,3340)==NONE);
    assert(gx_key_update(&k,true,4540)==CONNECT);
    assert(gx_key_update(&k,true,5900)==NONE);
    assert(gx_key_update(&k,false,5950)==NONE);
    assert(gx_key_update(&k,false,5990)==NONE);
    assert(gx_key_update(&k,false,6410)==NONE);
    puts("BOOT debounce, held-at-boot suppression, short/double/long press OK");
}

int main(void)
{
    keys();
    FILE *map=fopen(".work/gx054-hd.input","rb");
    assert(map && fread(hd,sizeof hd,1,map)==1);
    fclose(map);
    map=fopen(".work/gx054-old.input","rb");
    assert(map && fread(old,sizeof old,1,map)==1);
    fclose(map);
    assert(GX_FIRST_PAGE==DRIVE && !GX_CLOCKWISE);
    cluster_t ui={.page=GX_FIRST_PAGE,.brightness=100,.link=IDLE};
    capture("startup",ui);
    ui.phone.status=DISPLAY_WAIT_FIX;
    render(initial,&ui,&history);
    for (int y=0;y<85;y++) assert(!memcmp(f+y*WIDTH,initial+y*WIDTH,300*sizeof(*f)));
    ui.phone=(dashboard_state_t){.status=DISPLAY_TRACKING,.speed_valid=true,.speed_kmh=63,
        .course_valid=true,.course_tenths=571};
    ui.link=LIVE;
    ui.car=(vehicle_t){.at={1,0,1,1,1,1,1,1,1},.value={68,0,400,31.8,16.4,12875,12.72,44.6,18.706}};
    for(int i=0;i<60;i++) {
        dashboard_state_t s=ui.phone;
        s.speed_kmh=37+(i*7%61)/3+i/3;
        speed_history_update(&history,s,i);
    }
    ui.local_minute=29963125;
    capture("drive",ui);
    ui.angle=true;
    capture("front",ui);
    ui.car.value[CAR_SPEED]=188;capture("three",ui);ui.car.value[CAR_SPEED]=68;
    ui.open_doors=1; capture("door-demo",ui);
    ui.open_doors=0; ui.phone.day=true; capture("front-day",ui);
    ui.phone.day=false; ui.angle=false;
    render(f,&ui,&history);
    fixed_units(ui);
    render(f,&ui,&history);
    memcpy(initial,f,sizeof f);
    ui.map=hd;ui.position=(map_info_t){.hd=true,.id=4,.x=440,.y=208,.radius=28};ui.age=2;
    assert(!gx_page_update(&ui,NONE) && ui.page==DRIVE);
    render(f,&ui,&history);
    assert(memcmp(f,initial,sizeof f)==0);
    assert(gx_page_update(&ui,NEXT_PAGE) && ui.page==MAP);
    capture("map",ui);
    assert(f[200*WIDTH+640]==0x13df);
    assert(f[399*WIDTH+217]==hd[(MAP_HD_HEIGHT-1)*MAP_HD_WIDTH]);
    for (int x=0;x<880;x+=293) for (int y=0;y<416;y+=83) {
        ui.position.x=x;ui.position.y=y;ui.position.radius=96;
        render(f,&ui,&history);
        if (x==0 || x==879) {
            int cy=45+(y*309+207)/415;
            assert(f[cy*WIDTH+(x?967:312)]==0x13df);
        }
    }
    ui.position.x=440;ui.position.y=0;render(f,&ui,&history);
    assert(f[45*WIDTH+640]==0x13df);
    ui.position.x=78;ui.position.y=207;ui.age=59;
    capture("edge",ui);
    ui.map=old;ui.position=(map_info_t){0};ui.age=1;
    capture("legacy",ui);
    assert(gx_page_update(&ui,NEXT_PAGE) && ui.page==HISTORY);
    capture("history",ui);
    assert(gx_page_update(&ui,NEXT_PAGE) && !ui.energy && ui.page==DRIVE);
    ui.phone.day=true;ui.car.value[CAR_SPEED]=36;ui.car.value[KW]=-21.6;ui.car.value[KWH_100KM]=-60;
    ui.car.value[AMPS]=-54;
    capture("regen",ui);
    ui.phone.day=false; ui.car.value[CAR_SPEED]=0;ui.car.at[KWH_100KM]=0;
    ui.car.value[VOLTS]=394.51;ui.car.value[AMPS]=4.1;ui.car.value[KW]=1.617491;
    assert(gx_page_update(&ui,NEXT_PAGE) && gx_page_update(&ui,NEXT_PAGE) && gx_page_update(&ui,NEXT_PAGE));
    assert(ui.energy);
    capture("battery",ui);
    ui.car.at[CAR_SPEED]=0;
    assert(gx_page_update(&ui,NONE) && !ui.energy && ui.page==DRIVE);
    ui.car=(vehicle_t){0};ui.link=LOST;ui.phone.speed_kmh=126;
    strcpy(ui.info.fault,"MC+  /  ATZ  /  No reply  /  0 bytes  /  E781");
    capture("fault",ui);
    ui.phone=(dashboard_state_t){.status=DISPLAY_PAIRING,.passkey_visible=true,.passkey=12345};
    assert(!gx_page_update(&ui,NEXT_PAGE));
    capture("pair",ui);
    for (unsigned i=0;i<WIDTH*HEIGHT;i++) f[i]=(uint16_t)i;
    for (unsigned q=1;q<=4;q++) {
        gx_rotate(f,native,GX_CLOCKWISE,q*25);
        for (int i=0;i<65536;i++) {
            int at=(WIDTH-1-i%WIDTH)*HEIGHT+i/WIDTH;
            unsigned c=((i>>11)*q/4<<11)|(((i>>5)&63)*q/4<<5)|((i&31)*q/4);
            assert(native[at]==c);
        }
    }
    puts("Drive default with incoming map, page order, OBD park guard, HD edges, legacy map and 4 dim levels OK");
    puts("17 scenes, every panel pixel reversed 180 degrees vs GX V0.4 scan order OK");
}
