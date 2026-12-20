// Replay real vLinker callbacks and ticks. No socket, radio or car access.
#include "mock_ble.h"
#include "vlink.c"
static void advance(unsigned delay) { clock_us+=(int64_t)delay*1000; tick(NULL); }
static link_t read_link(void)
{
    link_info_t view;
    vehicle_t car;
    link_t link=vlink_read(&car,ms(),&view);
    if (link!=LIVE) for (int i=0;i<METRIC_COUNT;i++) assert(!car.at[i]);
    return link;
}
static void advertise_peer(const char *name,uint8_t type,uint8_t id)
{
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_DISC,.disc={name,strlen(name),{type,{id,2,3,4,5,6}}}};
    gap_cb(&ev,NULL);
}
static void expire_scan(void)
{
    assert(state==SCANNING);
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_DISC_COMPLETE};
    gap_cb(&ev,NULL);
}
static void drop(void)
{
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_DISCONNECT,.disconnect={.conn.conn_handle=5,.reason=8}};
    gap_cb(&ev,NULL);
}
static void connect_adapter(void)
{
    advertise_peer("vLinker MC-IOS",0,1);
    assert(state==LINKING);
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_CONNECT,.connect={0,5}};
    gap_cb(&ev,NULL);
    assert(state==SETUP && conn==5);
    // Fixture starts at the subscribed UART. The full discovery and ELM
    // initialization sequence is exercised separately in test_ble.c.
    rx=11; tx=14; ready=true; no_rsp=true;
    elm=(elm_t){.step=11}; next=ms();
    advance(40);
    assert(!strcmp(output,"22F40D\r"));
}
static void speed_reply(void)
{
    const char *line="1EE02E800462F40D00>";
    struct os_mbuf om={line,strlen(line),NULL};
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_NOTIFY_RX,.notify_rx={5,11,&om}};
    gap_cb(&ev,NULL);
    assert(read_link()==LIVE && snapshot.at[CAR_SPEED] && snapshot.value[CAR_SPEED]==0);
}
static void boot(vlink_peer_t nv)
{
    vlink_reset();
    vlink_restore(&nv);
    vlink_ready(1);
    advance(100);
}
int main(void)
{
    vlink_peer_t nv={0},change={0};
    boot(nv); advance(60000);
    assert(read_link()==IDLE && !sent && !vlink_take_change(&nv));
    boot((vlink_peer_t){.version=2,.address={1}});
    assert(read_link()==IDLE);
    vlink_toggle(); advance(10);
    assert(read_link()==SCANNING);
    connect_adapter();
    assert(!vlink_take_change(&nv));
    speed_reply();
    assert(vlink_take_change(&nv) && nv.version==1 && nv.address[0]==1);
    assert(!vlink_take_change(&change));
    drop();
    assert(read_link()==SCANNING && retry_at==ms()+2000);
    advance(1999); assert(state==LOST);
    advance(1); assert(state==SCANNING);
    advertise_peer("vLinker MC-IOS",0,9);
    advertise_peer("vLinker MC-IOS",1,1);
    advertise_peer("Unrelated",0,1);
    assert(state==SCANNING);
    connect_adapter(); speed_reply();
    assert(!vlink_take_change(&change));
    // Power up before the adapter. Wait for it to wake, then recover without GPS.
    boot(nv);
    assert(read_link()==SCANNING && state==IDLE);
    advance(900); expire_scan();
    assert(read_link()==SCANNING && retry_at==ms()+2000);
    advance(2000); connect_adapter(); speed_reply();
    assert(!vlink_take_change(&change));
    // Explicit disconnect clears the preference. A later disconnect event
    // must not reschedule a connection, even after a simulated power cycle.
    vlink_request(false); advance(50); drop();
    assert(read_link()==IDLE && vlink_take_change(&change) && !change.version);
    boot(change); advance(200000); assert(read_link()==IDLE);
    boot(nv); advance(1000); expire_scan();
    vlink_toggle(); advance(50); advance(80000);
    assert(read_link()==IDLE && !retry_at && vlink_take_change(&change) && !change.version);
    // Backoff is bounded, including scan timeout and adapter transport failure.
    boot(nv); advance(900);
    const unsigned delays[]={2000,4000,8000,16000,30000};
    for (unsigned i=0;i<5;i++) {
        if (i==0) { connect_adapter(); advance(2600); drop(); }
        else if (i==1) advance(21000);
        else expire_scan();
        assert(retry_at==ms()+delays[i] && read_link()==SCANNING);
        advance(delays[i]); assert(state==SCANNING);
    }
    expire_scan();
    advance(300000);
    assert(read_link()==NOT_FOUND && !retry_at && !vlink_take_change(&change));
    boot(nv); advance(1000); connect_adapter(); speed_reply();
    assert(!vlink_take_change(&change));
    vlink_toggle(); advance(50); drop(); advance(200000);
    assert(read_link()==IDLE && vlink_take_change(&change) && !change.version);
    puts("R3 MC+ manual learning, verified zero speed, boot, delayed wake, wrong address, loss, bounded retries and both stops OK");
}
