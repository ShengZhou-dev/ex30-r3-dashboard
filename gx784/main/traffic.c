#include "traffic.h"
#include <ctype.h>
#include <string.h>

// Existing authenticated app -> R3 -> MC+. The OBD session must already be
// live on fixed protocol 7. Do not auto search, poll ECUs, or transmit CAN.
// ELM327DSH: CSM1 (silent), CRA (clear receive filter), MA (monitor).
static const char *const settings[]={
    "ATCSM1\r","ATCRA\r","ATH1\r","ATS0\r","ATCAF0\r","ATD1\r"
};

void traffic_begin(traffic_t *t)
{
    *t=(traffic_t){.phase=TR_PREPARE};
}

void traffic_finish(traffic_t *t,uint8_t reason)
{
    t->phase=reason;
    t->pending=false;
    memset(t->ids,0,sizeof t->ids);
    memset(t->line,0,sizeof t->line);
    t->used=0;
}

static void reject(traffic_t *t)
{
    if (t->rejected<255) ++t->rejected;
}

// With ATH1, CAF0 and D1 the compact frame is 3 or 8 header digits,
// one hex DLC and exactly DLC bytes. Reject partial or ambiguous lines.
static bool count_frame(traffic_t *t,int64_t now)
{
    const unsigned len=t->used, h=(len&1)?8:3;
    if (len<=h || len>h+17) return false;
    unsigned dlc=(unsigned)(t->line[h]-'0');
    if (dlc>8 || len!=h+1+2*dlc) return false;
    uint32_t id=0;
    for (unsigned i=0;i<len;i++) {
        unsigned c=(unsigned char)t->line[i];
        if (!isxdigit(c)) return false;
        if (i<h) id=(id<<4)+(c<='9'?c-'0':c-'A'+10);
    }
    if (id>(h==3 ? 0x7ffu : 0x1fffffffu)) return false;
    int64_t elapsed=now-t->start;
    if (elapsed<0 || elapsed>=TR_DURATION_MS || t->phase!=TR_LISTEN) return true;
    uint16_t *bin=&t->bins[elapsed/10000];
    if (*bin==UINT16_MAX) { t->outcome=TR_FULL; return true; }
    ++*bin;
    if (h==8) id|=0x80000000u;
    if (t->distinct<255) {
        for (int i=0;i<t->distinct;i++) if (t->ids[i]==id) return true;
        t->ids[t->distinct++]=id;
    }
    return true;
}

static void line(traffic_t *t,int64_t now)
{
    t->line[t->used]=0;
    if (t->overflow) {
        reject(t);
        if (t->phase==TR_PREPARE) t->outcome=TR_ERROR;
    } else if (!strcmp(t->line,"?")) t->outcome=TR_UNSUPPORTED;
    else if (!strcmp(t->line,"BUFFERFULL")) t->outcome=TR_FULL;
    else if (t->phase==TR_PREPARE) {
        if (!strcmp(t->line,"OK")) t->ok=true;
        else t->outcome=TR_ERROR;
    } else if (!strcmp(t->line,"STOPPED")) {
        t->stopped=true;
        if (t->phase!=TR_STOPPING && !t->outcome) t->outcome=TR_ERROR;
    } else if (!count_frame(t,now)) {
        reject(t);
        if (strstr(t->line,"ERR") || strstr(t->line,"NODATA") ||
            strstr(t->line,"UNABLE") || strstr(t->line,"BUSY")) t->outcome=TR_ERROR;
    }
    t->overflow=false;
    t->used=0;
}

void traffic_feed(traffic_t *t,char c,int64_t now)
{
    if (!traffic_active(t) || !t->pending) return;
    if (c!='\r' && c!='\n' && c!='>') {
        if (c==' ' || c=='\t') return;
        if (t->used+1<sizeof t->line) t->line[t->used++]=(char)toupper((unsigned char)c);
        else t->overflow=true;
        return;
    }
    if (t->used || t->overflow) line(t,now);
    if (c!='>') return;
    t->pending=false;
    if (t->phase==TR_PREPARE && t->ok && !t->outcome && !t->cancel) {
        t->ok=false;
        t->step++;
        return;
    }
    uint8_t result=t->outcome;
    if (!result && t->cancel) result=TR_CANCELLED;
    if (!result && t->phase==TR_STOPPING && t->elapsed==30 &&
        (t->stopped || t->bins[0] || t->bins[1] || t->bins[2])) result=TR_COMPLETE;
    traffic_finish(t,result?result:TR_ERROR);
}

// Called only between finished BLE writes. A monitor interrupt is a single
// space, never an empty carriage return (which could repeat a command).
const char *traffic_step(traffic_t *t,int64_t now)
{
    if (!traffic_active(t)) return NULL;
    if (t->phase==TR_LISTEN) {
        int64_t ms=now-t->start;
        t->elapsed=ms>=TR_DURATION_MS?30:(uint8_t)(ms/1000);
        if (t->cancel || t->outcome || ms>=TR_DURATION_MS) {
            t->phase=TR_STOPPING;
            t->limit=now+2500;
            return " ";
        }
        return NULL;
    }
    if (t->pending) {
        if (now>=t->limit) traffic_finish(t,TR_NO_PROMPT);
        return NULL;
    }
    if (t->cancel) { traffic_finish(t,TR_CANCELLED); return NULL; }
    t->pending=true;
    if (t->step<sizeof settings/sizeof *settings) {
        t->limit=now+2000;
        return settings[t->step];
    }
    t->phase=TR_LISTEN;
    t->start=now;
    return "ATMA\r";
}

void traffic_report(const traffic_t *t,uint8_t out[TR_REPORT_SIZE])
{
    out[0]=t->phase; out[1]=t->elapsed;
    for (int i=0;i<3;i++) { out[2+2*i]=t->bins[i]; out[3+2*i]=t->bins[i]>>8; }
    out[8]=t->distinct;
    out[9]=t->rejected;
}
