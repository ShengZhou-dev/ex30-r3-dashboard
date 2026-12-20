#pragma once
// Common RGB565 drawing code. Each target compiles one renderer with its own stride.
#include "render.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint16_t code;
    int16_t left, top, width, height, advance;
    uint32_t offset;
} glyph_t;
#ifdef EX30_GX784
#include "gxfont.inc"
#else
#include "font.inc"
#endif

typedef struct { const glyph_t *glyphs; size_t count; } font_t;
#define FONT(name) ((font_t){name##_glyphs, sizeof(name##_glyphs) / sizeof(glyph_t)})
#define RGB(r,g,b) (((r) >> 3 << 11) | ((g) >> 2 << 5) | ((b) >> 3))
typedef struct { uint16_t bg, surface, line, quiet, ink, accent, fix, warn; } palette_t;
static const palette_t night = {RGB(6,10,15),RGB(17,25,35),RGB(46,59,72),RGB(164,181,196),
    RGB(241,246,249),RGB(125,191,255),RGB(105,224,192),RGB(246,190,111)};
static const palette_t day = {RGB(245,247,248),RGB(232,237,240),RGB(185,197,206),RGB(73,93,109),
    RGB(22,33,45),RGB(22,94,170),RGB(17,110,81),RGB(143,76,12)};

static const glyph_t *glyph(font_t font, unsigned code)
{
    for (size_t i = 0; i < font.count; ++i)
        if (font.glyphs[i].code == code) return font.glyphs + i;
    return NULL;
}

static uint16_t blend(uint16_t front, uint16_t back, int a)
{
    int r = ((front >> 11)*a + (back >> 11)*(15-a) + 7)/15;
    int g = (((front >> 5)&63)*a + ((back >> 5)&63)*(15-a) + 7)/15;
    int b = ((front&31)*a + (back&31)*(15-a) + 7)/15;
    return (r << 11) | (g << 5) | b;
}

/* The generated atlas uses one-byte Latin-1 code points, including degrees. */
static void label(uint16_t *frame, font_t font, int x, int baseline, const char *s,
                  uint16_t ink, int tracking, bool centered)
{
    if (centered) {
        int width = 0;
        for (const char *p=s; *p; ++p) {
            const glyph_t *g = glyph(font, (unsigned char)*p);
            if (g) width += g->advance + tracking;
        }
        x -= (width - tracking)/2;
    }
    for (; *s; ++s) {
        const glyph_t *g = glyph(font, (unsigned char)*s);
        if (!g) continue;
        for (int y=0; y<g->height; ++y) {
            for (int i=0; i<g->width; ++i) {
                int index = y*g->width+i;
                uint8_t pair = alpha[g->offset+index/2];
                int a = (index & 1) ? pair & 15 : pair >> 4;
                int px=x+g->left+i, py=baseline+g->top+y;
                if (a && (unsigned)px<WIDTH && (unsigned)py<HEIGHT) {
                    uint16_t *pixel=frame+py*WIDTH+px;
                    *pixel=blend(ink,*pixel,a);
                }
            }
        }
        x += g->advance + tracking;
    }
}

static void rect(uint16_t *f,int x,int y,int w,int h,uint16_t color)
{
    for (int j=y;j<y+h;++j)
        for (int i=x;i<x+w;++i) f[j*WIDTH+i]=color;
}

/* All primitives below have fixed, in-bounds instrument geometry. */
static void stroke(uint16_t *f,float x1,float y1,float x2,float y2,float width,uint16_t color)
{
    const float dx=x2-x1, dy=y2-y1, len2=dx*dx+dy*dy;
    const int pad=(int)ceilf(width/2)+1;
    for (int y=(int)fminf(y1,y2)-pad; y<=(int)fmaxf(y1,y2)+pad; ++y) {
        for (int x=(int)fminf(x1,x2)-pad; x<=(int)fmaxf(x1,x2)+pad; ++x) {
            float t=len2 ? ((x-x1)*dx+(y-y1)*dy)/len2 : 0;
            t=fminf(1,fmaxf(0,t));
            float distance=hypotf(x-x1-t*dx,y-y1-t*dy);
            float coverage=fminf(1,fmaxf(0,width/2+0.5f-distance));
            if (coverage>0 && (unsigned)x<WIDTH && (unsigned)y<HEIGHT) {
                uint16_t *p=f+y*WIDTH+x;
                *p=blend(color,*p,(int)lroundf(15*coverage));
            }
        }
    }
}

#include "car.inc"

static void box(uint16_t *f,int x,int y,int w,int h,int radius,uint16_t ink)
{
    for (int j=0;j<h;j++) {
        float dy=fmaxf(0,radius-0.5f-(j<h/2?j:h-1-j));
        float edge=radius-sqrtf(radius*radius-dy*dy);
        int pad=(int)edge;
        uint16_t *row=f+(y+j)*WIDTH+x;
        for (int i=pad+1;i<w-pad-1;i++) row[i]=ink;
        int a=lroundf(15*(1-edge+pad));
        row[pad]=blend(ink,row[pad],a);
        row[w-1-pad]=blend(ink,row[w-1-pad],a);
    }
}
static inline void line(uint16_t *f,int x,int y,int u,int v,uint16_t ink)
{
    stroke(f,x,y,u,v,2,ink);
}
static void dot(uint16_t *f,int x,int y,int r,uint16_t c)
{
    box(f,x-r,y-r,2*r,2*r,r,c);
}

static int width(font_t font,const char *s,int track)
{
    int w=0;
    for (;*s;s++) {
        const glyph_t *g=glyph(font,(unsigned char)*s);
        if (g) w+=g->advance+track;
    }
    return w-track;
}
#define CENTER(font,x,y,s,c,t) label(f,FONT(font),x,y,s,c,t,true)
#define TEXT(font,x,y,s,c) label(f,FONT(font),x,y,s,c,0,false)
#define RIGHT(font,x,y,s,c,t) label(f,FONT(font),(x)-width(FONT(font),s,t),y,s,c,t,false)

// Packed RGB565 interpolation, with a five-bit fraction and separate channels.
static inline unsigned mix5(unsigned a,unsigned b,int k)
{
    unsigned mask=0x07e0f81f;
    a=(a|(a<<16))&mask;
    b=(b|(b<<16))&mask;
    unsigned v=(a+(((b-a)*k)>>5))&mask;
    return (v|(v>>16))&65535;
}

// Static illustration only. No lane, traffic or proximity signals are inferred.
static void road(uint16_t *f,const palette_t *p,bool light,int cx,int horizon)
{
    const uint16_t sky=light?RGB(170,200,223):RGB(33,64,92);
    const uint16_t asphalt=light?RGB(155,171,192):RGB(33,49,68);
    const uint16_t paint=light?RGB(255,255,255):RGB(157,189,218);
    for (int y=60;y<465;y++) {
        int row=y-157+horizon;
        if ((unsigned)row>=HEIGHT) continue;
        int t=y-157, fade=t<0?(t+97)*256/97:(308-t)*256/308;
        int lane=44+((t*57)/100);
        for (int x=0;x<365;x++) {
            int jitter=((x*13+y*11+(x^y)*3)&7);
            int a=(fade*(365-x)/365+jitter)/8;
            uint16_t col=mix5(p->bg,t<0?sky:asphalt,a);
            if (t>=0) {
                int edge=abs(x*100-4400-t*57);
                int cover=160+t-edge;
                if (cover>0) {
                    int amount=(cover>100?100:cover)*(t<45?t*5:225)*(308-t)/212000;
                    col=mix5(col,paint,amount);
                } else if (x>lane) col=blend(p->bg,col,5);
                if (x<111 && abs(y-366)<18 && x*x+38*(y-366)*(y-366)<12100)
                    col=mix5(col,0,(12100-x*x-38*(y-366)*(y-366))/470);
            }
            f[row*WIDTH+cx-x]=f[row*WIDTH+cx+x]=col;
        }
    }
    for (int j=0;j<CAR_H;j++) for (int i=0;i<CAR_W;i++) {
        const uint8_t *src=&car[(j*CAR_W+i)*3];
        uint16_t *dst=f+(j+horizon+211-CAR_H)*WIDTH+cx-CAR_W/2+i;
        if (src[2]) *dst=blend(src[0]|(src[1]<<8),*dst,src[2]);
    }
}

static void trend(uint16_t *f,const speed_history_t *h,const palette_t *p,int cx,int cy)
{
    int peak=0,valid=0;
    if (h->started) for (int i=0;i<60;i++)
        if (h->speed[i]!=HISTORY_MISSING) { valid++; if (h->speed[i]>peak) peak=h->speed[i]; }
    int scale=peak<50?60:((peak+19)/20)*20;
    CENTER(tag,cx,cy-139,"SPEED   /   60 S",p->quiet,2);
    for (int i=0;i<5;i++) rect(f,cx-202,cy-95+48*i,405,1,p->line);
    if (!valid) { CENTER(body,cx,cy-12,"Waiting for speed",p->quiet,0); return; }
    int x0=0,y0=0;
    for (int i=0;i<60;i++) {
        int value=h->speed[(h->second+1+i)%60];
        if (value==HISTORY_MISSING) { x0=0;continue; }
        int x=cx-201+402*i/59,y=cy+97-192*value/scale;
        if (x0) stroke(f,x0,y0,x,y,3,p->accent);
        if (i==59 || !x0) dot(f,x,y,4,p->accent);
        x0=x;y0=y;
    }
    char text[32];
    snprintf(text,sizeof text,"Peak   %d km/h",peak);
    CENTER(body,cx,cy+151,text,p->ink,0);
}

static void compass(uint16_t *f,dashboard_state_t gps,const palette_t *p,uint16_t bg,int x,int y)
{
    dot(f,x,y,31,p->line);
    dot(f,x,y,29,bg);
    const char *points[]={"N","NE","E","SE","S","SW","W","NW"};
    float angle=gps.course_tenths*.00174532925f;
    dot(f,x+lroundf(30*sinf(angle)),y-lroundf(30*cosf(angle)),4,p->accent);
    CENTER(body,x,y+8,points[((gps.course_tenths+225)/450)%8],p->ink,0);
}

// Separate axes for net discharge and recovery. Log scaling preserves small
// loads. The pointer always tracks kW, even when the main value is kWh/100 km.
int power_pixels(float kw)
{
    if (!isfinite(kw) || fabsf(kw)<.05f) return 0;
    int height=kw>0?89:53;
    float limit=kw>0?200.f:100.f;
    int length=lroundf(height*log1pf(fminf(limit,fabsf(kw)))/log1pf(limit));
    if (length<4) length=4;
    return kw>0?length:-length;
}

static void gauge(uint16_t *f,int x,int zero,const vehicle_t *v,const palette_t *p)
{
    box(f,x-4,zero-93,8,150,4,p->line);
    const int ticks[]={-89,-59,-29,26,53};
    for (unsigned i=0;i<sizeof ticks/sizeof *ticks;i++)
        rect(f,x-12,zero+ticks[i],5,2,p->quiet);
    rect(f,x-13,zero-1,24,2,p->quiet);
    if (!v->at[KW]) return;
    const int d=power_pixels(v->value[KW]);
    uint16_t color=d<0?p->fix:d>0?p->accent:p->ink;
    if (d) rect(f,x-4,d>0?zero-d:zero+1,8,abs(d)-1,color);
    // Moving pointer is distinct from the fixed zero mark.
    box(f,x-9,zero-d-2,18,5,2,color);
}

static void charge_row(uint16_t *f,int x,int y,const vehicle_t *v,const palette_t *p,uint16_t bg)
{
    metric_t source=vehicle_charge(v);
    bool valid=source!=METRIC_COUNT;
    float percent=valid?v->value[source]:0;
    char text[16];
    if (valid) snprintf(text,sizeof text,"%.0f",percent);
    else strcpy(text,"--");
    box(f,x,y-16,32,17,3,p->quiet);
    rect(f,x+32,y-12,3,9,p->quiet);
    rect(f,x+2,y-14,28,13,bg);
    if (valid) rect(f,x+4,y-12,lroundf(24*percent/100),9,percent<15?p->warn:p->ink);
    TEXT(num,x+44,y+4,text,valid?p->ink:p->quiet);
    TEXT(body,x+46+width(FONT(num),text,0),y+4,"%",valid?p->ink:p->quiet);
    if (source==BMS_SOC) TEXT(tag,x+44,y+26,"BMS",p->quiet);
}

static void energy_readings(uint16_t *f,const vehicle_t *v,const palette_t *p,int cx,int cy,const char *hint)
{
    box(f,cx-206,cy-176,412,352,18,p->surface);
    CENTER(body,cx,cy-131,"Battery details",p->ink,0);
    const metric_t metrics[]={SOC,BMS_SOC,VOLTS,AMPS,KW};
    const char *names[]={"Dash charge","BMS charge","Pack voltage","Pack current","Net power"};
    const char *units[]={"%.0f%%","%.1f%%","%.2f V","%.1f A","%.2f kW"};
    for (unsigned i=0;i<5;i++) {
        char text[24];
        int y=cy-78+46*i;
        metric_t m=metrics[i];
        if (v->at[m]) snprintf(text,sizeof text,units[i],v->value[m]);
        else strcpy(text,"--");
        rect(f,cx-176,y-31,352,1,p->line);
        TEXT(body,cx-174,y,names[i],p->quiet);
        RIGHT(body,cx+172,y,text,v->at[m]?p->ink:p->quiet,0);
    }
    CENTER(tag,cx,cy+152,hint,p->accent,0);
}

static inline void energy_panel(uint16_t *f,const vehicle_t *v,const palette_t *p,bool narrow,uint16_t bg,int left,int top)
{
    const bool moving=v->at[CAR_SPEED] && v->value[CAR_SPEED]>=CONSUMPTION_MIN_KMH;
    const metric_t main_metric=moving?KWH_100KM:KW;
    const bool valid=v->at[main_metric]!=0;
    float value=valid?v->value[main_metric]:0;
    if (fabsf(value)<.05f) value=0;
    char number[24];
    if (valid) snprintf(number,sizeof number,fabsf(value)<100?"%.1f":"%.0f",value);
    else strcpy(number,"--");
    uint16_t color=valid?(value<0?p->fix:p->ink):p->quiet;
    if (narrow) {
        CENTER(num,left+69,top+(moving?52:66),number,color,0);
        CENTER(tag,left+69,top+(moving?77:92),moving?"kWh/100 km":"kW",p->quiet,0);
    } else {
        int track=width(FONT(power),number,0)>122?-3:0;
        font_t face=width(FONT(power),number,track)<=(moving?156:135)?FONT(power):FONT(num);
        label(f,face,left+20,top+(moving?58:89),number,color,track,false);
        if (moving) TEXT(tag,left+22,top+82,"kWh/100 km",p->quiet);
        else TEXT(tag,left+25+width(face,number,track),top+89,"kW",p->quiet);
    }
    if (moving) {
        char power[24];
        float kw=v->at[KW] && fabsf(v->value[KW])>=.05f?v->value[KW]:0;
        if (v->at[KW]) snprintf(power,sizeof power,"%.1f kW",kw);
        else strcpy(power,"-- kW");
        color=v->at[KW]?(kw<0?p->fix:p->accent):p->quiet;
        label(f,FONT(body),left+(narrow?69:22),top+113,power,color,0,narrow);
    }
    charge_row(f,left+22,top+(moving?150:(narrow?138:133)),v,p,bg);
    gauge(f,left+(narrow?161:207),top+111,v,p);
}

static inline void phone_icon(uint16_t *f,int x,int y,uint16_t c,uint16_t bg)
{
    box(f,x,y,16,26,4,c); box(f,x+2,y+2,12,22,2,bg);
    rect(f,x+5,y+20,6,2,c);
}
