// Synthetic notifications only. Use the actual vLinker state machine and timers.
#include "mock_ble.h"
#include "vlink.c"

static void advance(int amount) { clock_us+=(int64_t)amount*1000; tick(NULL); }
static void receive_text(const char *text)
{
    struct os_mbuf o={text,strlen(text),NULL};
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_NOTIFY_RX,.notify_rx={5,11,&o}};
    gap_cb(&ev,NULL);
}
static void fixture(void)
{
    clock_us+=5000000;
    vlink_reset();
    vlink_peer_t nv={.version=1,.address={1,2,3,4,5,6}};
    vlink_restore(&nv);
    vlink_ready(1);
    retry_at=0;
    conn=5; rx=11; tx=14; ready=no_rsp=verified=true;
    elm=(elm_t){.step=11};
    elm.data.at[CAR_SPEED]=ms();
    next=ms();
    publish(LIVE);
}
static void prepare(void)
{
    fixture();
    unsigned old=sent;
    vlink_traffic_request(true);
    const char *only[]={"ATCSM1\r","ATCRA\r","ATH1\r","ATS0\r","ATCAF0\r","ATD1\r"};
    for(int i=0;i<6;i++) {
        advance(20);
        assert(sent==old+i+1 && !strcmp(output,only[i]));
        assert(state==SETUP && probe.phase==TR_PREPARE && !snapshot.at[CAR_SPEED]);
        receive_text("O"); receive_text("K\r\n>");
    }
    advance(20);
    assert(probe.phase==TR_LISTEN && sent==old+7 && !strcmp(output,"ATMA\r"));
}
static void restored(int result)
{
    unsigned old=sent;
    advance(20);
    assert(probe.phase==result && !probing && !elm.waiting && sent==old);
    advance(180);
    assert(sent==old+1 && !strcmp(output,"ATZ\r"));
    receive_text("ELM327 v2.1\r>");
    advance(50);
    assert(!strcmp(output,"ATE0\r"));
}
static void report(void)
{
    uint8_t b[TR_REPORT_SIZE];
    vlink_traffic_status(b);
    assert(fwrite(b,1,sizeof b,stdout)==sizeof b);
}
int main(void)
{
    fixture();
    advance(20); // One outstanding poll. Never interleave an adapter command.
    assert(!strcmp(output,"22F40D\r"));
    unsigned old=sent;
    vlink_traffic_request(true); advance(20);
    assert(sent==old && await_quiet);
    receive_text("1EE02E800462F40D0A>");
    advance(20);
    assert(!probing && probe.phase==TR_MOVING && sent==old);
    fixture();
    vlink_traffic_request(true); advance(2000);
    assert(!probing && probe.phase==TR_MOVING);
    fixture(); vlink_traffic_request(true); advance(20);
    assert(!strcmp(output,"ATCSM1\r"));
    receive_text("?\r>"); restored(TR_UNSUPPORTED);
    fixture(); vlink_traffic_request(true); advance(20);
    receive_text("OK\r?\r>"); restored(TR_UNSUPPORTED);
    fixture(); vlink_traffic_request(true); advance(20);
    vlink_traffic_request(false); advance(20); receive_text("OK>"); restored(TR_CANCELLED);

    fixture(); vlink_traffic_request(true); advance(20);
    old=sent; receive_text("OK>"); advance(1800);
    assert(probe.phase==TR_MOVING && sent==old);
    restored(TR_MOVING);
    prepare(); old=sent;
    receive_text("1232A"); receive_text("ABB\r\n123 2 AA BB\r");
    receive_text("not a frame\rFFFF\r1FFFFFFF8AABB\r");
    advance(9999); assert(sent==old && probe.elapsed==9);
    advance(1); receive_text("1F FF FF FF 8 00 01 02 03 04 05 06 07\r");
    advance(10000); receive_text("1232aabb\r456100\r");
    advance(9999); assert(sent==old && probe.elapsed==29);
    report();
    advance(1); assert(sent==old+1 && !strcmp(output," ") && probe.phase==TR_STOPPING);
    receive_text("789100\rSTOPPED\r>");
    assert(probe.phase==TR_COMPLETE && probe.distinct==3 && probe.rejected==3);
    assert(probe.bins[0]==2 && probe.bins[1]==1 && probe.bins[2]==2);
    report();
    restored(TR_COMPLETE);

    prepare(); old=sent; advance(30000);
    assert(sent==old+1 && !strcmp(output," "));
    receive_text("STOPPED\r>");
    assert(probe.phase==TR_COMPLETE && !probe.distinct && !probe.rejected);
    report(); restored(TR_COMPLETE);
    prepare(); advance(30000); receive_text(">"); restored(TR_ERROR);
    prepare(); advance(1000); vlink_traffic_request(false); advance(20);
    assert(!strcmp(output," ")); receive_text("STOPPED\r>"); restored(TR_CANCELLED);
    prepare(); vlink_toggle(); advance(20);
    assert(!strcmp(output," ") && saved_only); receive_text("STOPPED>"); restored(TR_CANCELLED);
    prepare(); receive_text("BUFFER FULL\r>"); restored(TR_FULL);
    prepare(); receive_text("CAN ERROR\r>"); restored(TR_ERROR);
    prepare(); receive_text("?\r>"); restored(TR_UNSUPPORTED);
    prepare(); receive_text("STOPPED\r>"); restored(TR_ERROR);
    prepare(); advance(30000); old=sent;
    advance(2500); advance(20); advance(90000);
    assert(probe.phase==TR_NO_PROMPT && state==LOST && sent==old && !retry_at);
    prepare();
    struct ble_gap_event ev={.type=BLE_GAP_EVENT_DISCONNECT,.disconnect={.conn.conn_handle=5,.reason=8}};
    gap_cb(&ev,NULL);
    assert(probe.phase==TR_LOST && !probing && !await_quiet && !retry_at);
    prepare();
    for (unsigned i=0;i<6000;i++) {
        char frame[32]; snprintf(frame,sizeof frame,"%03X100\r",i%2048);
        receive_text(frame);
    }
    assert(probe.distinct==255 && probe.bins[0]==6000);
    for (unsigned i=0;i<400;i++) receive_text("ZZZ\r");
    assert(probe.rejected==255);
    vlink_reset(); assert(probe.phase==TR_LOST && !probing);
    return 0;
}
