#include "vlink.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"

#define TAG "vlink"
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static vehicle_t snapshot;
static link_t published;
static link_info_t published_info;
static enum { UNCHANGED, TOGGLE, START, STOP } requested;
static vlink_peer_t pending_save;
static bool save_pending;

// NimBLE default event queue owns everything below. GPS advertising has its
// own connection-specific callback and does not share this link's state.
static struct ble_npl_callout clock_event;
static bool initialized, running;
static uint8_t addr_type;
static link_t state;
static uint16_t conn=BLE_HS_CONN_HANDLE_NONE;
static int64_t deadline, next;
static elm_t elm;
static struct ble_gatt_svc svcs[8];
static unsigned service, count;
static uint16_t tx, rx, last, cccd;
static bool no_rsp, indicate, ready, writing;
static link_info_t info;
static const char *stage;
static uint16_t profile, received;
static vlink_peer_t remembered, candidate;
static bool remember_enabled, saved_only, verified;
static unsigned attempts;
static int64_t retry_at, live_since;
static const unsigned waits_ms[]={2000,4000,8000,16000,30000};
// vLinker UART profile, in NimBLE little-endian order. Some hardware
// revisions expose a short UUID serial service instead.
static const ble_uuid128_t vgate_uart=BLE_UUID128_INIT(
    0xf2,0xc3,0xf0,0xae,0xa9,0xfa,0x15,0x8c,0x9d,0x49,0xae,0x73,0x71,0x0a,0x81,0xe7);
static const ble_uuid128_t vgate_serial=BLE_UUID128_INIT(
    0x9f,0x9f,0x00,0xc1,0x58,0xbd,0x32,0xb6,0x9e,0x4c,0x21,0x9c,0xc9,0xd6,0xf8,0xbe);
static int gap_cb(struct ble_gap_event *ev,void *arg);
static int64_t ms(void) { return esp_timer_get_time()/1000; }

#ifdef EX30_GX784
// The NimBLE queue owns the monitor, including reads of the status characteristic.
// The display task only posts start/stop intents.
static traffic_t probe;
static bool probing,await_quiet;
static int64_t start_limit;
static int probe_request;

void vlink_traffic_request(bool start)
{
    portENTER_CRITICAL(&lock);
    probe_request=start?1:-1;
    portEXIT_CRITICAL(&lock);
}

void vlink_traffic_status(uint8_t out[TR_REPORT_SIZE])
{
    traffic_report(&probe,out);
}

static void probe_lost(void)
{
    if (probe.phase==TR_LISTEN || probe.phase==TR_STOPPING) saved_only=false;
    if (traffic_active(&probe)) traffic_finish(&probe,TR_LOST);
    probing=await_quiet=false;
}
#endif

static bool valid_peer(const vlink_peer_t *peer)
{
    static const uint8_t empty[6]={0};
    return peer->version==1 && peer->type<=1 && memcmp(peer->address,empty,6)!=0;
}

// Called once from the display task before starting NimBLE.
void vlink_restore(const vlink_peer_t *peer)
{
    remember_enabled=true;
    remembered=valid_peer(peer)?*peer:(vlink_peer_t){0};
}

static void remember(vlink_peer_t peer)
{
    if (!remember_enabled || !memcmp(&peer,&remembered,sizeof peer)) return;
    remembered=peer;
    // No flash operations in the NimBLE callbacks.
    portENTER_CRITICAL(&lock);
    pending_save=peer;
    save_pending=true;
    portEXIT_CRITICAL(&lock);
}

bool vlink_take_change(vlink_peer_t *peer)
{
    portENTER_CRITICAL(&lock);
    bool changed=save_pending;
    if (changed) *peer=pending_save;
    save_pending=false;
    portEXIT_CRITICAL(&lock);
    return changed;
}

void vlink_toggle(void)
{
    portENTER_CRITICAL(&lock);
    requested=TOGGLE;
    portEXIT_CRITICAL(&lock);
}

void vlink_request(bool connect)
{
    portENTER_CRITICAL(&lock);
    requested=connect?START:STOP;
    portEXIT_CRITICAL(&lock);
}

link_t vlink_read(vehicle_t *data,int64_t now,link_info_t *detail)
{
    portENTER_CRITICAL(&lock);
    *data=snapshot;
    *detail=published_info;
    link_t result=published;
    portEXIT_CRITICAL(&lock);
    vehicle_expire(data,now);
    return result;
}

static void publish(link_t status)
{
#ifdef EX30_GX784
    if (status<SETUP || status>=NOT_FOUND) probe_lost();
#endif
    if (status==LIVE && remember_enabled && elm.data.at[CAR_SPEED]) {
        if (!verified && valid_peer(&candidate)) {
            verified=true;
            live_since=ms();
            remember(candidate);
            saved_only=true;
        }
        // A brief, repeatedly dropping connection must not create an endless loop.
        if (verified && ms()-live_since>=30000) attempts=0;
    }
    if (status!=state && status>=NOT_FOUND && saved_only && valid_peer(&remembered) &&
        attempts<sizeof waits_ms/sizeof waits_ms[0]) {
        retry_at=ms()+waits_ms[attempts++];
        ESP_LOGI(TAG,"MC+ retry %u in %u ms",attempts,waits_ms[attempts-1]);
    }
    if (state!=status) ESP_LOGI(TAG,"MC+ state %d",status);
    state=status;
    if (status<=SCANNING) {
        info=(link_info_t){0};
        stage="Scan";
        profile=received=0;
    }
    portENTER_CRITICAL(&lock);
    // Existing iPhone clients can cancel during backoff just like a scan.
    published=retry_at?SCANNING:status;
    published_info=info;
    if (retry_at) published_info.progress="Retrying MC+";
    else if (status==SCANNING && saved_only) published_info.progress="Auto MC+";
    snapshot=status==LIVE ? elm.data : (vehicle_t){0};
    portEXIT_CRITICAL(&lock);
}

static void finish(link_t status)
{
    link_t old=state;
    ready=writing=false;
    publish(status);
    if (old==SCANNING) ble_gap_disc_cancel();
    if (conn!=BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);
    else if (old==LINKING) ble_gap_conn_cancel();
}

// Only locally generated labels/counters, never reply contents or device IDs.
// A local close also triggers DISCONNECT. Keep the original failure on screen.
static void fault(const char *reason,int code)
{
    char suffix[24]="",channel[12]="";
    if (code) snprintf(suffix,sizeof suffix," %X",(unsigned)code);
    if (profile) snprintf(channel,sizeof channel,"  /  %04X",profile);
    snprintf(info.fault,sizeof info.fault,"MC+  /  %s  /  %s%s  /  %u bytes%s",
             stage,reason,suffix,received,channel);
    ESP_LOGW(TAG,"%s",info.fault);
}

static void fail(link_t status,const char *reason,int code)
{
    fault(reason,code);
    finish(status);
}

static int written(uint16_t h,const struct ble_gatt_error *err,struct ble_gatt_attr *attr,void *arg)
{
    if (h!=conn || (state!=SETUP && state!=LIVE)) return 0;
    writing=false;
    if (err->status) fail(BAD_ADAPTER,"Write error",err->status);
    else if (!ready) {
        ready=true;
        next=ms()+100;
        ESP_LOGI(TAG,"Notifications enabled, service %04X rx %u tx %u",profile,rx,tx);
    }
    return 0;
}

static int descriptor(uint16_t h,const struct ble_gatt_error *err,uint16_t value,
                      const struct ble_gatt_dsc *dsc,void *arg)
{
    if (h!=conn || state!=SETUP) return 0;
    if (!err->status) {
        if (value==rx && ble_uuid_u16(&dsc->uuid.u)==0x2902) cccd=dsc->handle;
        return 0;
    }
    uint8_t flags[]={indicate?2:1,0};
    if (err->status!=BLE_HS_EDONE) fail(BAD_ADAPTER,"GATT error",err->status);
    else if (!cccd) fail(BAD_ADAPTER,"No descriptor",0);
    else {
        stage="Subscribe";
        int rc=ble_gattc_write_flat(h,cccd,flags,2,written,NULL);
        if (rc) fail(BAD_ADAPTER,"Write error",rc);
    }
    return 0;
}

static void try_service(void);
static int characteristic(uint16_t h,const struct ble_gatt_error *err,
                          const struct ble_gatt_chr *ch,void *arg)
{
    if (h!=conn || state!=SETUP) return 0;
    if (!err->status) {
        uint16_t id=ble_uuid_u16(&ch->uuid.u);
        ESP_LOGI(TAG,"Characteristic %04x handle %u flags %x",id,ch->val_handle,ch->properties);
        if (rx && !last) last=ch->def_handle-1;
        if (!ble_uuid_cmp(&svcs[service].uuid.u,&vgate_uart.u) &&
            ble_uuid_cmp(&ch->uuid.u,&vgate_serial.u)) return 0;
        if ((ch->properties&(BLE_GATT_CHR_F_NOTIFY|BLE_GATT_CHR_F_INDICATE)) && (!rx || id==0xfff1)) {
            rx=ch->val_handle;
            last=0;
            indicate=!(ch->properties&BLE_GATT_CHR_F_NOTIFY);
        }
        if ((ch->properties&(BLE_GATT_CHR_F_WRITE|BLE_GATT_CHR_F_WRITE_NO_RSP)) && (!tx || id==0xfff2)) {
            tx=ch->val_handle;
            no_rsp=!!(ch->properties&BLE_GATT_CHR_F_WRITE_NO_RSP);
        }
    } else if (err->status==BLE_HS_EDONE) {
        if (!last) last=svcs[service].end_handle;
        if (!tx || !rx || last<=rx) { ++service; try_service(); }
        else {
            stage="Descriptor";
            int rc=ble_gattc_disc_all_dscs(h,rx,last,descriptor,NULL);
            if (rc) fail(BAD_ADAPTER,"GATT error",rc);
        }
    } else fail(BAD_ADAPTER,"GATT error",err->status);
    return 0;
}

static void try_service(void)
{
    rx=tx=cccd=last=0;
    stage="Channel";
    if (service>=count) { fail(BAD_ADAPTER,"No UART",0); return; }
    const struct ble_gatt_svc *svc=&svcs[service];
    profile=ble_uuid_cmp(&svc->uuid.u,&vgate_uart.u) ? ble_uuid_u16(&svc->uuid.u) : 0xe781;
    int rc=ble_gattc_disc_all_chrs(conn,svc->start_handle,svc->end_handle,characteristic,NULL);
    if (rc) fail(BAD_ADAPTER,"GATT error",rc);
}

static int discovered(uint16_t h,const struct ble_gatt_error *err,
                      const struct ble_gatt_svc *svc,void *arg)
{
    if (h!=conn || state!=SETUP) return 0;
    if (!err->status) {
        uint16_t id=ble_uuid_u16(&svc->uuid.u);
        ESP_LOGI(TAG,"Service %04x [%u,%u]",id,svc->start_handle,svc->end_handle);
        bool vgate=ble_uuid_cmp(&svc->uuid.u,&vgate_uart.u)==0;
        if ((vgate || id==0xfff0 || id==0xffe0 || id==0x18f0 || id==0xbeef) && count<8) {
            unsigned i=count++;
            if (i && vgate) { svcs[i]=svcs[0]; i=0; }
            svcs[i]=*svc;
        }
    } else if (err->status==BLE_HS_EDONE) try_service();
    else fail(BAD_ADAPTER,"GATT error",err->status);
    return 0;
}

static bool match(const struct ble_gap_disc_desc *adv)
{
    struct ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields,adv->data,adv->length_data) || !fields.name) return false;
    const char *names[]={"vLinker MC-IOS","vLinker MC+","vLinker MC","vLinker MC+ IOS","vLinker MC+ BLE","vLinker MC-BLE","vLinker MC+-IOS"};
    for (unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++)
        if (fields.name_len==strlen(names[i]) &&
            !strncasecmp((const char *)fields.name,names[i],fields.name_len)) return true;
    return false;
}

static void receive(struct os_mbuf *om)
{
#ifdef EX30_GX784
    if (probing) {
        int64_t now=ms();
        for (struct os_mbuf *b=om;b;b=SLIST_NEXT(b,om_next))
            for (size_t i=0;i<b->om_len;i++) traffic_feed(&probe,b->om_data[i],now);
        return;
    }
#endif
    if (!ready || !elm.waiting) return;
    for (struct os_mbuf *b=om;b;b=SLIST_NEXT(b,om_next)) {
        for (size_t i=0;i<b->om_len;i++) {
            if (received<65535) received++;
            result_t r=elm_feed(&elm,b->om_data[i],ms());
            if (r==MORE) continue;
            if (r!=PROMPT) {
                ESP_LOGW(TAG,"MC+ stopped at step %u, error %d",elm.step,r);
                if (r==REJECT) fail(BAD_ADAPTER,"Unexpected reply",0);
                else fail(NO_DATA,"No valid data",0);
                return;
            }
            if (state==SETUP) ESP_LOGI(TAG,"MC+ %s prompt, %u bytes",stage,received);
            for (int j=0;j<METRIC_COUNT;j++) if (elm.data.at[j]) { publish(LIVE); break; }
            next=ms()+30;
            return; // one command in flight, ignore trailing padding
        }
    }
}

static int gap_cb(struct ble_gap_event *ev,void *arg)
{
    switch(ev->type) {
    case BLE_GAP_EVENT_DISC:
        if (state==SCANNING && match(&ev->disc)) {
            ble_addr_t peer=ev->disc.addr;
            vlink_peer_t seen={.version=1,.type=peer.type};
            memcpy(seen.address,peer.val,sizeof seen.address);
            if (saved_only && memcmp(&seen,&remembered,sizeof seen)) break;
            candidate=seen;
            stage="Connect";
            publish(LINKING);
            deadline=ms()+11000;
            int rc=ble_gap_disc_cancel();
            if (!rc) rc=ble_gap_connect(addr_type,&peer,10000,NULL,gap_cb,NULL);
            if (rc) fail(LOST,"BLE error",rc);
        }
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (state==SCANNING) publish(NOT_FOUND);
        break;
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status) {
            if (state==LINKING) {
                fault("BLE error",ev->connect.status);
                publish(LOST);
            }
        } else if (state!=LINKING) {
            ble_gap_terminate(ev->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
        } else {
            conn=ev->connect.conn_handle;
            verified=false;
            service=count=0;
            elm=(elm_t){0};
            ready=writing=false;
            stage="Services";
            publish(SETUP);
            deadline=ms()+13000;
            int rc=ble_gattc_disc_all_svcs(conn,discovered,NULL);
            if (rc) fail(BAD_ADAPTER,"GATT error",rc);
        }
        break;
    case BLE_GAP_EVENT_NOTIFY_RX:
        if (conn!=BLE_HS_CONN_HANDLE_NONE && ev->notify_rx.conn_handle==conn &&
            ev->notify_rx.attr_handle==rx && (state==SETUP || state==LIVE))
            receive(ev->notify_rx.om);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        if (ev->disconnect.conn.conn_handle==conn) {
            conn=BLE_HS_CONN_HANDLE_NONE;
            ready=writing=false;
            if (state==LIVE || state==SETUP) {
                fault("BLE lost",ev->disconnect.reason);
                publish(LOST);
            }
        }
        break;
    default: break;
    }
    return 0;
}

static void start_scan(int64_t now,bool automatic)
{
    const struct ble_gap_disc_params scan={.itvl=144,.window=48,.passive=0,.filter_duplicates=0};
    saved_only=automatic;
    retry_at=0;
    publish(SCANNING);
    deadline=now+21000;
    int rc=ble_gap_disc(addr_type,20000,&scan,gap_cb,NULL);
    if (rc) { fault("BLE error",rc); publish(LOST); }
}

#ifdef EX30_GX784
static bool speed_zero(int64_t now)
{
    vehicle_t fresh=elm.data;
    vehicle_expire(&fresh,now);
    return state==LIVE && ready && fresh.at[CAR_SPEED] && fresh.value[CAR_SPEED]==0;
}

static void probe_tick(int64_t now)
{
    if (writing) {
        if (now>=deadline) {
            traffic_finish(&probe,TR_NO_PROMPT);
            saved_only=false;
            fail(LOST,"Monitor write",0);
        }
        return;
    }
    if (!traffic_active(&probe)) {
        probing=false;
        ESP_LOGI(TAG,"Passive test ended, state %u",probe.phase);
        if (probe.phase==TR_NO_PROMPT) {
            // Never resume polling over an unconfirmed monitor session.
            saved_only=false;
            fail(LOST,"Monitor timeout",0);
            return;
        }
        // Only after a prompt. Restore all adapter defaults through the normal
        // initialization path (ATZ first), with no cached vehicle readings.
        elm=(elm_t){0};
        next=now+150;
        info.progress="Restoring MC+";
        publish(SETUP);
        return;
    }
    if (probe.phase==TR_PREPARE && !probe.pending && !probe.cancel) {
        // Settings can take long enough to invalidate the last stationary sample.
        vehicle_t fresh=elm.data;
        vehicle_expire(&fresh,now);
        if (!fresh.at[CAR_SPEED] || fresh.value[CAR_SPEED]!=0) {
            traffic_finish(&probe,TR_MOVING);
            return;
        }
    }
    uint8_t before=probe.phase;
    const char *cmd=traffic_step(&probe,now);
    if (probe.phase!=before && traffic_active(&probe)) {
        info.progress=probe.phase==TR_LISTEN?"Listening 30 s":"Stopping test";
        publish(SETUP);
    }
    if (!cmd) return;
    stage="Listen";
    writing=!no_rsp;
    deadline=now+2000;
    int rc=no_rsp ? ble_gattc_write_no_rsp_flat(conn,tx,cmd,strlen(cmd)) :
        ble_gattc_write_flat(conn,tx,cmd,strlen(cmd),written,NULL);
    if (rc) fail(LOST,"Monitor write",rc);
}
#endif

static void tick(struct ble_npl_event *event)
{
    if (!running) return;
    int64_t now=ms();
    portENTER_CRITICAL(&lock);
    bool active=retry_at || (state>=SCANNING && state<=LIVE);
    bool start=requested==START || (requested==TOGGLE && !active);
    bool stop=requested==STOP || (requested==TOGGLE && active);
    requested=UNCHANGED;
#ifdef EX30_GX784
    int intent=probe_request;
    probe_request=0;
#endif
    portEXIT_CRITICAL(&lock);
#ifdef EX30_GX784
    if ((stop || intent<0) && (probing || await_quiet)) {
        stop=false; // BOOT cancels the test without forgetting MC+.
        if (await_quiet) {
            await_quiet=false;
            traffic_finish(&probe,TR_CANCELLED);
        } else probe.cancel=true;
    } else if (intent>0 && !stop && !probing && !await_quiet) {
        traffic_begin(&probe);
        await_quiet=true;
        start_limit=now+2500;
    }
    if (await_quiet) {
        if (!speed_zero(now) || now>=start_limit) {
            await_quiet=false;
            traffic_finish(&probe,TR_MOVING);
        } else if (!writing && !elm.waiting && now>=next) {
            await_quiet=false;
            probing=true;
            info.progress="Preparing test";
            publish(SETUP);
        }
    }
    if (probing) {
        probe_tick(now);
        ble_npl_callout_reset(&clock_event,ble_npl_time_ms_to_ticks32(20));
        return;
    }
#endif
    if (stop) {
        retry_at=0;
        saved_only=false;
        remember((vlink_peer_t){0});
        if (active) finish(IDLE);
    } else if (start && !active && conn==BLE_HS_CONN_HANDLE_NONE) {
        attempts=0;
        start_scan(now,false);
    } else if (retry_at && now>=retry_at && conn==BLE_HS_CONN_HANDLE_NONE) {
        start_scan(now,true);
    }
    if (state>=SCANNING && state<=LIVE && now>=deadline &&
        (!ready || writing || elm.waiting)) {
        ESP_LOGW(TAG,"Timeout in state %u step %u",state,elm.step);
        if (state==SCANNING) finish(NOT_FOUND);
        else if (!ready) fail(LOST,"BLE timeout",0);
        else if (writing) fail(LOST,"Write timeout",0);
        else fail(LOST,received?"No prompt":"No reply",0);
    } else if (ready && !writing && !elm.waiting && now>=next) {
        char cmd[20];
        const char *req=elm_request(&elm);
        stage=req;
        received=0;
        if (state==SETUP && (!info.progress || req[0]!='A')) {
            info.progress=req[0]=='A' ? "Init MC+" : "Reading MC+";
            publish(SETUP);
        }
        size_t n=strlen(req);
        memcpy(cmd,req,n);
        cmd[n++]='\r';
        writing=!no_rsp;
        deadline=now+(elm.step==0?4500:2500);
        int rc=no_rsp ? ble_gattc_write_no_rsp_flat(conn,tx,cmd,n) :
                         ble_gattc_write_flat(conn,tx,cmd,n,written,NULL);
        if (rc) fail(LOST,"Write error",rc);
    }
    ble_npl_callout_reset(&clock_event,ble_npl_time_ms_to_ticks32(
        state>=SCANNING && state<=LIVE ? 20 : 100));
}

void vlink_reset(void)
{
    portENTER_CRITICAL(&lock);
    requested=UNCHANGED;
#ifdef EX30_GX784
    probe_request=0;
#endif
    portEXIT_CRITICAL(&lock);
    running=false;
    retry_at=0;
    if (initialized) ble_npl_callout_stop(&clock_event);
    conn=BLE_HS_CONN_HANDLE_NONE;
    ready=writing=false;
    publish(RADIO_START);
}

void vlink_ready(uint8_t type)
{
    addr_type=type;
    if (!initialized) {
        ble_npl_callout_init(&clock_event,nimble_port_get_dflt_eventq(),tick,NULL);
        initialized=true;
    }
    running=true;
    attempts=0;
    saved_only=valid_peer(&remembered);
    retry_at=saved_only?ms()+1000:0;
    ESP_LOGI(TAG,"MC+ startup: %s",saved_only?"saved adapter":"manual first connection");
    publish(IDLE);
    ble_npl_callout_reset(&clock_event,ble_npl_time_ms_to_ticks32(100));
}
