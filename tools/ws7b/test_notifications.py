"""Replay a notification through the local IDF 5.5.4 receive function.
Run from the repository root after building, with IDF_PATH set.
This test uses a mock transport and does not connect to devices.
"""
import os
import sys
from pathlib import Path
from subprocess import run
build=Path(sys.argv[1] if len(sys.argv)>1 else 'gx784/build')
work=Path('.work')
work.mkdir(exist_ok=True)
src=(Path(os.environ['IDF_PATH']) / 'components/bt/host/nimble/nimble/nimble/host/src/ble_att_svr.c').read_text()
notify=src[src.index("int\nble_att_svr_rx_notify("):src.index('int\nble_att_svr_rx_notify_multi(')]
gps=Path('main/gps_receiver.c').read_text()
guard=gps[gps.index('    struct ble_gap_conn_desc desc;',gps.index('static int on_write(')):gps.index('#ifdef EX30_WIDE_MAP\n    if (ble_uuid_cmp')]
config=(build/'config/sdkconfig.h').read_text()
assert '#define CONFIG_BT_NIMBLE_SM_LVL 0\n' in config
assert '#define CONFIG_BT_NIMBLE_SM_SC_ONLY 1' in config
assert '#define CONFIG_BT_NIMBLE_SM_LEGACY ' not in config
assert gps.count('BLE_GATT_CHR_F_WRITE_ENC')==gps.count('BLE_GATT_CHR_F_WRITE_AUTHEN')==gps.count('.min_key_size = 16')==3
assert 'BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN' in gps
assert 'ble_hs_cfg.sm_mitm = 1;' in gps
pre=r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "sdkconfig.h"
#define EX30_VLINK 1
#define BLE_GAP_ROLE_SLAVE 1
#define BLE_ATT_ERR_INSUFFICIENT_AUTHEN 5
#define MYNEWT_VAL(x) 1
#define BLE_HS_ENOMEM 6
#define BLE_HS_EBADDATA 7
#define le16toh(x) (x)
struct ble_gap_sec_state {int encrypted,authenticated,key_size;};
struct ble_gap_conn_desc {int role;struct ble_gap_sec_state sec_state;};
struct ble_att_notify_req {uint16_t banq_handle;};
struct os_mbuf {uint8_t *om_data;};
static struct ble_gap_conn_desc link;
static struct {int sm_sec_lvl;} ble_hs_cfg;
static int calls,drops;
static int ble_att_svr_pullup_req_base(struct os_mbuf **p,unsigned n,void *u){return 0;}
static void ble_att_svr_get_sec_state(uint16_t h, struct ble_gap_sec_state *s){*s=link.sec_state;}
static void os_mbuf_free_chain(struct os_mbuf *p){drops++;}
static void os_mbuf_adj(struct os_mbuf *p,unsigned n){p->om_data+=n;}
static void ble_gap_notify_rx_event(uint16_t h, uint16_t a,struct os_mbuf *p,int i){
 assert(a==11 && !strcmp((char *)p->om_data,"ELM327 v2.2\r>")); calls++;
}
static int ble_gap_conn_find(uint16_t h,struct ble_gap_conn_desc *out){*out=link;return 0;}
'''
post=r'''
static void deliver(int level, int encrypted){
 struct {struct ble_att_notify_req head;char bytes[32];} packet={{11},"ELM327 v2.2\r>"};
 struct os_mbuf in={(uint8_t *)&packet}, *p=&in;
 link.sec_state.encrypted=encrypted;ble_hs_cfg.sm_sec_lvl=level;
 assert(!ble_att_svr_rx_notify(5,4,&p) && !p);
}
int main(void) {
 deliver(3,0); assert(drops==1 && calls==0);
 deliver(CONFIG_BT_NIMBLE_SM_LVL,0); assert(drops==1 && calls==1);
 deliver(CONFIG_BT_NIMBLE_SM_LVL,1); assert(drops==1 && calls==2);
 int successes=0;
 for(int role=0;role<2;role++)for(int enc=0;enc<2;enc++)for(int auth=0;auth<2;auth++)for(int key=7;key<=16;key++) {
   link=(struct ble_gap_conn_desc){role,{enc,auth,key}};
   int ok=!gps_guard(3);assert(ok==(role==1 && enc && auth && key==16));successes+=ok;
 }
 assert(successes==1);
 puts("IDF 5.5.4 ble_att_svr_rx_notify (mock transport): v0.5.1 unencrypted notification dropped; v0.5.2 encrypted + unencrypted delivered. GPS write guard: 80 cases OK.");
}
'''
Path('.work/ws7-notification-gate.c').write_text(pre+notify+'static int gps_guard(uint16_t connection){\n'+guard+'return 0;\n}'+post)
run(['cc','-std=c11','-O1','-fsanitize=undefined,address','-I'+str(build/'config'),'.work/ws7-notification-gate.c','-o','.work/ws7-notification-gate'],check=True)
run(['.work/ws7-notification-gate'],check=True)
