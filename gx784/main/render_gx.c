#include "cluster_draw.h"
#include "wide_render.h"
#include "front.inc"
#include <time.h>

_Static_assert(WIDTH==1280 && HEIGHT==400,"GX landscape frame required");

// Fit the entire snapshot, including its attribution. If the marker would
// be under an instrument, fit the map between the two readouts instead.
static void map_view(uint16_t *f,const cluster_t *ui,const palette_t *p)
{
    const map_info_t pin=ui->position;
    const bool hd=pin.hd, valid=hd && map_pin_valid(pin);
    const int sw=hd?MAP_HD_WIDTH:MAP_WIDTH,sh=hd?MAP_HD_HEIGHT:MAP_HEIGHT;
    const bool fit=valid && (pin.x<112 || pin.x>768 ||
        (ui->local_minute && pin.y<60 && pin.x>=300 && pin.x<=580));
    const int w=fit?656:(hd?846:842),h=fit?310:400;
    const int left=(WIDTH-w)/2,top=(HEIGHT-h)/2;
    // Precompute horizontal interpolation once per frame. Endpoints are exact.
    uint16_t col[846];
    for (int x=0;x<w;x++) col[x]=(x*(sw-1)*32+(w-1)/2)/(w-1);
    for (int y=0;y<h;y++) {
        const int fy=(y*(sh-1)*32+(h-1)/2)/(h-1);
        const uint16_t *a=ui->map+(fy>>5)*sw;
        const uint16_t *b=(fy>>5)+1<sh?a+sw:a;
        uint16_t *out=f+(top+y)*WIDTH+left;
        for (int x=0;x<w;x++) {
            int u=col[x]>>5,v=u+1<sw?u+1:u,k=col[x]&31;
            unsigned c=mix5(mix5(a[u],a[v],k),mix5(b[u],b[v],k),fy&31);
            int edge=x<w/2?x:w-1-x;
            // Keep the attribution strip and all of the reduced map opaque.
            if (!fit && edge<104 && y<h-48) {
                int opacity=edge*32/104;
                if (y>h-80 && opacity<y-h+80) opacity=y-h+80;
                c=mix5(p->bg,c,opacity);
            }
            out[x]=c;
        }
    }
    if (!valid) return;
    int cx=left+(pin.x*(w-1)+(sw-1)/2)/(sw-1);
    int cy=top+(pin.y*(h-1)+(sh-1)/2)/(sh-1);
    int r=pin.radius*w/sw;
    uint16_t blue=ui->age>=15?p->quiet:RGB(19,121,255);
    // Clip the marker itself as well as its accuracy ring on edge fixes.
    int outer=r>14?r:14;
    for (int y=-outer;y<=outer;y++) for (int x=-outer;x<=outer;x++) {
        if ((unsigned)(cx+x-left)>=(unsigned)w || (unsigned)(cy+y-top)>=(unsigned)h) continue;
        uint16_t *d=f+(cy+y)*WIDTH+cx+x;
        int d2=x*x+y*y;
        if (d2<=121) *d=blue;
        else if (d2<=196) *d=RGB(255,255,255);
        else if (d2<=r*r) *d=mix5(*d,blue,6);
    }
}

// Keep the units and the battery row anchored, even during OBD dropouts.
static void gx_energy(uint16_t *f,const vehicle_t *v,const palette_t *p,uint16_t panel)
{
    const bool valid=v->at[KW]!=0;
    const float kw=valid && fabsf(v->value[KW])>=.05f?v->value[KW]:0;
    char value[24];
    if (valid) snprintf(value,sizeof value,fabsf(kw)<100?"%.1f":"%.0f",kw);
    else strcpy(value,"--");
    int tracking=width(FONT(power),value,0)>124?-3:0;
    font_t face=width(FONT(power),value,tracking)<=126?FONT(power):FONT(num);
    label(f,face,1019,168,value,!valid?p->quiet:kw<0?p->fix:p->ink,tracking,false);
    RIGHT(body,1183,168,"kW",p->quiet,0);

    const bool consumption=valid && v->at[CAR_SPEED] &&
        v->value[CAR_SPEED]>=CONSUMPTION_MIN_KMH && v->at[KWH_100KM];
    float rate=consumption?v->value[KWH_100KM]:0;
    if (fabsf(rate)<.05f) rate=0;
    if (consumption) snprintf(value,sizeof value,fabsf(rate)<100?"%.1f":"%.0f",rate);
    else strcpy(value,"--");
    TEXT(body,1021,215,value,!consumption?p->quiet:rate<0?p->fix:p->accent);
    RIGHT(tag,1183,215,"kWh/100 km",p->quiet,0);
    charge_row(f,1023,256,v,p,panel);
    gauge(f,1208,217,v,p);
}

static void instruments(uint16_t *f,const cluster_t *ui,const palette_t *p)
{
    dashboard_state_t s=select_speed(ui->phone,&ui->car);
    uint16_t panel=s.day?RGB(234,240,245):RGB(13,19,26);
    box(f,24,92,270,216,18,panel);
    box(f,986,92,270,216,18,panel);
    char buf[20];
    if (s.speed_valid) snprintf(buf,sizeof buf,"%u",s.speed_kmh);
    else strcpy(buf,"--");
    const char *src=ui->car.at[CAR_SPEED]?"OBD":!s.speed_valid?"":s.status==DISPLAY_ESTIMATE?"GPS EST":"GPS";
    if (ui->phone.course_valid && width(FONT(speed),buf,-5)<150)
        compass(f,ui->phone,p,panel,81,181);
    RIGHT(speed,267,229,buf,s.speed_valid?p->ink:p->quiet,-5);
    RIGHT(body,265,271,"km/h",p->quiet,0);
    TEXT(tag,51,270,src,s.status==DISPLAY_ESTIMATE?p->warn:p->quiet);
    gx_energy(f,&ui->car,p,panel);
}

static void status(uint16_t *f,const cluster_t *ui,const palette_t *p)
{
    const char *link[]={"Starting","BLE offline","Hold BOOT  /  MC+","Searching...","Linking MC+","BLE linked",
                        "MC+","Retry MC+","Reconnect","No data / Retry","Check MC+"};
    if (ui->info.progress && (ui->link==SETUP || ui->link==SCANNING))
        link[ui->link]=ui->info.progress;
    uint16_t c=ui->link==LIVE?p->fix:ui->link>=NOT_FOUND || ui->link==RADIO_FAIL?p->warn:p->quiet;
    dot(f,1243-width(FONT(tag),link[ui->link],0)-16,35,5,c);
    RIGHT(tag,1243,41,link[ui->link],ui->link==IDLE?p->ink:c,0);
    char text[38];
    if (ui->page==MAP && ui->map && ui->phone.status!=DISPLAY_PAIRING) {
        if (ui->age>=3600) snprintf(text,sizeof text,"Last fix  %u h ago",ui->age/3600);
        else if (ui->age>=60) snprintf(text,sizeof text,"Last fix  %u min ago",ui->age/60);
        else snprintf(text,sizeof text,"%s  %u s ago",ui->age>=15?"Last fix":"Position",ui->age);
        TEXT(tag,34,41,text,ui->age>=15?p->warn:p->quiet);
    } else if (ui->phone.course_valid) {
        snprintf(text,sizeof text,"%u\260",((ui->phone.course_tenths+5)/10)%360);
        TEXT(tag,34,41,text,p->quiet);
    }
    if (ui->link>=NOT_FOUND) RIGHT(tag,1243,70,"Hold BOOT",p->quiet,0);
    else if (ui->brightness<100) {
        snprintf(text,sizeof text,"Display  %u%%",ui->brightness);
        RIGHT(tag,1243,70,text,p->quiet,0);
    }
    const vehicle_t *v=&ui->car;
    if (ui->link>=LOST && ui->info.fault[0] && ui->page==DRIVE && ui->phone.status!=DISPLAY_PAIRING) {
        int w=width(FONT(tag),ui->info.fault,0)+36;
        box(f,640-w/2,336,w,38,10,p->surface);
        CENTER(tag,640,361,ui->info.fault,p->warn,0);
    }
    if (v->at[TEMP]) {
        TEXT(tag,35,346,"Battery",p->quiet);
        snprintf(text,sizeof text,"%.1f \260C",v->value[TEMP]);
        TEXT(body,110,347,text,p->ink);
    }
    if (v->at[VOLTS]) {
        TEXT(tag,35,378,"Voltage",p->quiet);
        snprintf(text,sizeof text,"%.0f V",v->value[VOLTS]);
        TEXT(body,110,379,text,p->ink);
    }
    if (v->at[ODO]) {
        snprintf(text,sizeof text,"%.0f km",v->value[ODO]);
        RIGHT(tag,1230-width(FONT(body),text,0),361,"ODO",p->quiet,0);
        RIGHT(body,1243,362,text,p->ink,0);
    }
}

// Soft platform light for the front three-quarter view. Only the rear view has lanes.
static void showroom(uint16_t *f,const palette_t *p)
{
    const uint16_t tint=p==&day?RGB(194,211,225):RGB(42,73,98);
    for (int y=48;y<355;y++) {
        for (int x=-308;x<=308;x++) {
            int d=95000-x*x-4*(y-202)*(y-202);
            if (d<=0) continue;
            unsigned c=mix5(p->bg,tint,d/4000);
            int shade=43000-x*x-50*(y-298)*(y-298);
            if (shade>0) c=mix5(c,0,shade/(p==&day?2500:1600));
            f[y*WIDTH+640+x]=c;
        }
    }
    for (int y=0;y<FRONT_H;y++) for (int x=0;x<FRONT_W;x++) {
        const uint8_t *s=&front[(y*FRONT_W+x)*3];
        uint16_t *d=f+(y+55)*WIDTH+640-FRONT_W/2+x;
        if (s[2]) *d=blend(s[0]|(s[1]<<8),*d,s[2]);
    }
}

static void clock_face(uint16_t *f,const cluster_t *ui,const palette_t *p)
{
    if (!ui->local_minute) return;
    const time_t seconds=(time_t)ui->local_minute*60;
    struct tm local;
    if (!gmtime_r(&seconds,&local)) return;
    char date[24],hm[12];
    if (!strftime(date,sizeof date,"%Y-%m-%d",&local) ||
        !strftime(hm,sizeof hm,"%H:%M",&local)) return;
    if (ui->page==MAP && ui->map) box(f,521,5,238,38,14,p->bg);
    RIGHT(body,644,32,date,p->quiet,0);
    rect(f,658,15,1,17,p->line);
    TEXT(num,673,35,hm,p->ink);
}

// Preview only until this vehicle supplies verified per-door measurements.
// Bits 0..3 denote front left, front right, rear left, rear right.
static void door_notice(uint16_t *f,unsigned mask,const palette_t *p)
{
    if (!(mask&15)) return;
    const int x=918,y=208;
    const uint16_t amber=RGB(255,168,49);
    box(f,x-48,y-68,96,136,20,p->surface);
    box(f,x-18,y-49,36,82,12,p->quiet);
    box(f,x-14,y-35,28,54,7,p->bg);
    box(f,x-12,y-23,24,34,4,p->quiet);
    for (int i=0;i<4;i++) if (mask&(1u<<i)) {
        const int side=(i&1)?1:-1, hinge=y+(i<2?-31:-6);
        stroke(f,x+side*21,hinge,x+side*36,hinge+16,5,amber);
    }
    CENTER(tag,x,y+56,"OPEN",p->warn,1);
}

void render(uint16_t *f,const cluster_t *ui,const speed_history_t *history)
{
    const palette_t *p=ui->phone.day?&day:&night;
    rect(f,0,0,WIDTH,HEIGHT,p->bg);
    if (ui->phone.status==DISPLAY_PAIRING) {
        CENTER(body,640,127,"Pair EX30 GPS",p->quiet,0);
        if (ui->phone.passkey_visible) {
            char code[12];
            snprintf(code,sizeof code,"%06u",(unsigned)(ui->phone.passkey%1000000));
            CENTER(charge,640,223,code,p->ink,3);
            CENTER(tag,640,274,"Enter on iPhone",p->accent,1);
        }
    } else if (ui->energy) energy_readings(f,&ui->car,p,640,200,"BOOT to close");
    else if (ui->page==MAP && ui->map) map_view(f,ui,p);
    else if (ui->page==HISTORY) trend(f,history,p,640,200);
    else {
        if (ui->angle && ui->page==DRIVE) showroom(f,p);
        else road(f,p,ui->phone.day,640,97);
        if (ui->page==MAP)
            CENTER(tag,640,368,ui->disabled?"Enable map in EX30 GPS":
                   ui->phone.status==DISPLAY_NO_PHONE?"Open EX30 GPS for map":"Waiting for position",p->quiet,0);
    }
    instruments(f,ui,p);
    status(f,ui,p);
    clock_face(f,ui,p);
    if (ui->phone.status!=DISPLAY_PAIRING && !ui->energy) door_notice(f,ui->open_doors,p);
}
