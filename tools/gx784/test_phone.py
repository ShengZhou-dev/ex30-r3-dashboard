"""Exercise the actual R3 phone recovery callback in isolation on a host."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
code = (root/'main/gps_receiver.c').read_text()
callback = code[code.index('static void check_phone('):code.index('\n#endif',code.index('static void check_phone('))]
stubs = r'''
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
struct ble_npl_event { int unused; };
struct ble_gap_conn_desc { int role; };
enum { BLE_HS_CONN_HANDLE_NONE=65535, BLE_GAP_ROLE_SLAVE=1, BLE_ERR_REM_USER_CONN_TERM=19 };
static bool watch_running,active;
static int role=1, phone_watch, phone_handle=65535, stopped, cleared, calls, attempts;
static int64_t phone_activity, us;
#define ESP_LOGW(...)
static int64_t esp_timer_get_time(void){return us;}
static int ble_gap_conn_find(int h, struct ble_gap_conn_desc *d){
    assert(h==21); d->role=role; return role<0;
}
static int ble_gap_terminate(int h,int why){
    assert(h==21 && role==1 && why==19); stopped++;return 0;
}
static void reset_link(bool up){ assert(!up);cleared++; }
static bool ble_gap_adv_active(void){return active;}
static void advertise(void){attempts++; active=attempts>1;}
static int ble_npl_time_ms_to_ticks32(int t){return t;}
static void ble_npl_callout_reset(int *e,int t){assert(e==&phone_watch && t==2000);calls++;}
'''
checks = r'''
int main(void) {
    check_phone(NULL);assert(!calls);
    watch_running=true;
    check_phone(NULL);assert(attempts==1 && !active);
    check_phone(NULL);assert(attempts==2 && active);
    check_phone(NULL);assert(attempts==2);
    active=false;phone_handle=21;us=90000000;
    check_phone(NULL);assert(!stopped && attempts==2);
    us++;
    check_phone(NULL);check_phone(NULL);
    assert(stopped==1 && phone_activity==us);
    role=0;us+=90000001;
    check_phone(NULL);assert(stopped==1 && cleared==1 && attempts==3 && active);
    phone_handle=21;role=-1;
    check_phone(NULL);assert(stopped==1 && cleared==2);
    puts("R3 advertising retry, idle slot, vanished handle and MC+ role isolation OK");
}
'''
with tempfile.TemporaryDirectory() as d:
    target=Path(d)/'phone'
    subprocess.run(['cc','-x','c','-','-std=c11','-Wall','-Werror','-o',target],
                   input=stubs+callback+checks,text=True,check=True)
    subprocess.run([target],check=True)
