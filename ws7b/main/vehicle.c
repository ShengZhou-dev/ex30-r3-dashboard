#include "vehicle.h"
#include <string.h>
#include <ctype.h>

// One outstanding command. Only adapter settings and seven single-frame
// ReadDataByIdentifier requests, no strings constructed from remote input.
typedef struct {
    const char *cmd;
    const char *rx;
    uint8_t bytes;
    metric_t metric;
} request_t;
#define SPEED {"22F40D","1EE02E80",1,CAR_SPEED}
static const request_t plan[] = {
    {.cmd="ATZ"},{.cmd="ATE0"},{.cmd="ATL0"},{.cmd="ATH1"},{.cmd="ATSP7"},{.cmd="ATS0"},{.cmd="ATM0"},{.cmd="ATAT1"},
    {.cmd="ATSHD01701"},{.cmd="ATCP1D"},{.cmd="ATCRA1EE02E80"}, SPEED, SPEED, SPEED, SPEED,
    {.cmd="ATSHD01635"},{.cmd="ATCP1D"},{.cmd="ATCRA1EC6AE80"},
    // SEA BECM: separate voltage from state of charge. Keep the V/A pair adjacent.
    {"224803","1EC6AE80",2,VOLTS},{"224802","1EC6AE80",2,AMPS},
    {"224801","1EC6AE80",2,BMS_SOC},
    {"22491B","1EC6AE80",2,TEMP},{"22DD01","1EC6AE80",3,ODO},
    {.cmd="ATSHD01601"},{.cmd="ATCP1D"},{.cmd="ATCRA1EC02E80"},{"22D901","1EC02E80",1,SOC},
};
enum { LOOP=8, END=sizeof(plan)/sizeof(plan[0]) };
enum { SPEED_LIFE_MS=1800, SAMPLE_SPAN_MS=1000, POWER_LIFE_MS=2500 };

const char *elm_request(elm_t *s)
{
    if (s->waiting) return NULL;
    s->waiting=true;
    s->used=0;
    s->overflow=s->accepted=false;
    if (plan[s->step].metric==VOLTS) s->voltage_at=0;
    return plan[s->step].cmd;
}

static int hexval(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

static bool decode(elm_t *s,int64_t now)
{
    const request_t *r=&plan[s->step];
    const char *p=s->line;
    if (!r->rx) {
        if (s->step==0) return strstr(p,"ELM") || strstr(p,"VLINK") || strstr(p,"OBD") || !strcmp(p,"OK");
        return !strcmp(p,"OK");
    }
    // ATH1: extended ID, ISO-TP single-frame length, positive service + DID,
    // big-endian data, optional padding. Reject echo, other ECUs and NRCs.
    if (s->used<16+2*r->bytes || s->used>24 || (s->used&1) || memcmp(p,r->rx,8) ||
        p[8]!='0' || p[9]!='3'+r->bytes || memcmp(p+10,"62",2) || memcmp(p+12,r->cmd+2,4))
        return false;
    int raw=0;
    for (unsigned i=16;i<s->used;i++) {
        int nibble=hexval(p[i]);
        if (nibble<0) return false;
        if (i<16+2*r->bytes) raw=raw*16+nibble;
    }
    float v=raw;
    vehicle_t *d=&s->data;
    switch (r->metric) {
    case CAR_SPEED:
        if (raw==255) return false;
        s->speed_in_cycle=true;
        if (raw<CONSUMPTION_MIN_KMH || now-d->at[CAR_SPEED]>=SPEED_LIFE_MS)
            d->at[KWH_100KM]=0;
        break;
    case SOC: if (raw>100) return false; break;
    case BMS_SOC:
        if (raw>50000) return false;
        v=raw/500.f;
        break;
    case VOLTS:
        if (raw<20000 || raw>50000) return false;
        // Do not publish new volts alongside last cycle's current and power.
        s->pending_volts=raw*.01f;
        s->voltage_at=now;
        return true;
    case AMPS:
        if (raw==65535) return false;
        v=(raw-16384)*.1f;
        break;
    case TEMP: v=raw*.01f-50; if (v>150) return false; break;
    case ODO: if (raw==0xffffff) return false; break;
    default: return false;
    }
    d->value[r->metric]=v;
    d->at[r->metric]=now;
    return true;
}

static void finish_power_sample(elm_t *s)
{
    vehicle_t *d=&s->data;
    const int64_t t=d->at[AMPS];
    d->at[KW]=d->at[KWH_100KM]=0;
    d->at[VOLTS]=s->voltage_at;
    d->value[VOLTS]=s->pending_volts;
    s->voltage_at=0;
    if (!s->accepted) { d->at[AMPS]=0; return; }
    if (!d->at[VOLTS] || t<d->at[VOLTS] || t-d->at[VOLTS]>SAMPLE_SPAN_MS) return;
    d->value[KW]=d->value[AMPS]*d->value[VOLTS]*.001f;
    d->at[KW]=t;
    // One OBD poll cycle only. Later speed updates must never rescale old kW.
    if (!s->speed_in_cycle || !d->at[CAR_SPEED] || d->value[CAR_SPEED]<CONSUMPTION_MIN_KMH ||
        t<d->at[CAR_SPEED] || t-d->at[CAR_SPEED]>SAMPLE_SPAN_MS) return;
    d->value[KWH_100KM]=d->value[KW]*100.f/d->value[CAR_SPEED];
    d->at[KWH_100KM]=t;
}

result_t elm_feed(elm_t *s,char c,int64_t now)
{
    if (!s->waiting) return MORE;
    if (c!='\r' && c!='\n' && c!='>') {
        if (c!=' ' && c!='\t') {
            if (s->used+1<sizeof(s->line) && c>0) s->line[s->used++]=(char)toupper((unsigned char)c);
            else s->overflow=true;
        }
        return MORE;
    }
    s->line[s->used]=0;
    if (s->used && !s->overflow && !s->accepted) s->accepted=decode(s,now);
    s->overflow=false;
    s->used=0;
    if (c!='>') return MORE;
    s->waiting=false;
    if (!plan[s->step].rx && !s->accepted) return REJECT;
    if (plan[s->step].rx) {
        if (s->accepted) s->misses=0;
        else if (++s->misses>=12) return UNAVAILABLE;
    }
    // Fast V/A pair on every pass. Skip the whole gateway setup on passes
    // where no dash SOC is due. No added ECU switches or concurrent requests.
    switch (plan[s->step].metric) {
    case VOLTS:
        if (!s->accepted) s->data.at[VOLTS]=s->data.at[KW]=s->data.at[KWH_100KM]=0;
        break;
    case AMPS:
        finish_power_sample(s);
        if (s->cycle%2) s->step=END-1;
        break;
    case TEMP:
        if (s->cycle%6) s->step=END-1;
        break;
    default: break;
    }
    if (++s->step==END) {
        s->step=LOOP;
        s->speed_in_cycle=false;
        ++s->cycle;
    }
    return PROMPT;
}

void vehicle_expire(vehicle_t *d,int64_t now)
{
    static const unsigned life[METRIC_COUNT] = {
        [CAR_SPEED]=SPEED_LIFE_MS, [SOC]=15000, [VOLTS]=5000, [AMPS]=5000,
        [TEMP]=20000, [ODO]=60000, [KW]=POWER_LIFE_MS, [BMS_SOC]=15000, [KWH_100KM]=POWER_LIFE_MS,
    };
    for (unsigned i=0;i<METRIC_COUNT;++i)
        if (now-d->at[i]>=life[i] || now<d->at[i]) d->at[i]=0;
    if (!d->at[CAR_SPEED] || !d->at[KW] || d->value[CAR_SPEED]<CONSUMPTION_MIN_KMH)
        d->at[KWH_100KM]=0;
}

metric_t vehicle_charge(const vehicle_t *d)
{
    if (d->at[SOC]) return SOC;
    if (d->at[BMS_SOC]) return BMS_SOC;
    return METRIC_COUNT;
}

dashboard_state_t select_speed(dashboard_state_t gps,const vehicle_t *car)
{
    if (car->at[CAR_SPEED]) {
        gps.speed_valid=true;
        gps.speed_kmh=(uint16_t)car->value[CAR_SPEED];
        gps.status=DISPLAY_TRACKING;
    }
    return gps;
}
