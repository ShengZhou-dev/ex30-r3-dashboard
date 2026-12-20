#include <string.h>
#include <stdio.h>
#include <assert.h>
#include "vlink.h"
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) (void)(x)
#define portEXIT_CRITICAL(x) (void)(x)
#define ESP_LOGI(t,...) (void)0
#define ESP_LOGW(t,...) (void)0
#define BLE_HS_CONN_HANDLE_NONE 65535
#define BLE_ERR_REM_USER_CONN_TERM 19
#define BLE_HS_EDONE 14
#define BLE_GATT_CHR_F_NOTIFY 16
#define BLE_GATT_CHR_F_INDICATE 32
#define BLE_GATT_CHR_F_WRITE 8
#define BLE_GATT_CHR_F_WRITE_NO_RSP 4
#define BLE_UUID128_INIT(...) {{0,{__VA_ARGS__}}}
#define SLIST_NEXT(b,member) (b)->member
enum { BLE_GAP_EVENT_DISC,BLE_GAP_EVENT_DISC_COMPLETE,BLE_GAP_EVENT_CONNECT,
       BLE_GAP_EVENT_NOTIFY_RX,BLE_GAP_EVENT_DISCONNECT };
struct os_mbuf { const char *om_data; unsigned om_len; struct os_mbuf *om_next; };
typedef struct { uint16_t id; uint8_t val[16]; } uuid;
typedef struct {uuid u;} ble_uuid128_t;
typedef struct {uint8_t type,val[6];} ble_addr_t;
struct ble_gap_disc_desc { const char *data; size_t length_data; ble_addr_t addr; };
struct ble_gap_event { int type; struct ble_gap_disc_desc disc; struct {int status;unsigned conn_handle;} connect;
    struct {int conn_handle,attr_handle;struct os_mbuf *om;} notify_rx;
    struct {struct {int conn_handle;} conn; int reason;} disconnect; };
struct ble_hs_adv_fields {const char *name; size_t name_len;};
struct ble_gap_disc_params {int itvl,window,passive,filter_duplicates;};
struct ble_npl_callout {int dummy;};
struct ble_npl_event {int dummy;};
struct ble_gatt_svc { ble_uuid128_t uuid; unsigned start_handle,end_handle; };
struct ble_gatt_chr { ble_uuid128_t uuid; unsigned val_handle,def_handle,properties; };
struct ble_gatt_dsc { ble_uuid128_t uuid; unsigned handle; };
struct ble_gatt_error { int status; };
struct ble_gatt_attr { int dummy; };
static int64_t clock_us;
static char output[48];
static unsigned sent;
#define esp_timer_get_time() clock_us
#define ble_gap_disc_cancel() 0
#define ble_gap_terminate(a,b) (void)0
#define ble_gap_conn_cancel() (void)0
#define ble_gap_disc(...) 0
#define ble_gap_connect(...) 0
#define ble_gattc_disc_all_svcs(...) 0
#define ble_gattc_disc_all_chrs(...) 0
#define ble_gattc_disc_all_dscs(...) 0
#define ble_uuid_u16(a) (a)->id
#define ble_uuid_cmp(a,b) memcmp(a,b,sizeof(uuid))
#define ble_npl_callout_reset(...) (void)0
#define ble_npl_callout_init(...) (void)0
#define ble_npl_callout_stop(...) (void)0
static int ble_hs_adv_parse_fields(struct ble_hs_adv_fields *f,const char *d,size_t n)
{f->name=d;f->name_len=n;return 0;}
static int ble_gattc_write_no_rsp_flat(unsigned h,unsigned t,const void *cmd,unsigned n)
{assert(h==5 && n<48);memcpy(output,cmd,n);output[n]=0;sent++;return 0;}
#define ble_gattc_write_flat(a,b,c,d,cb,arg) ble_gattc_write_no_rsp_flat(a,b,c,d)
