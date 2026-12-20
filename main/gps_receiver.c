#include "gps_receiver.h"
#ifdef EX30_VLINK
#include "vlink.h"
#endif
#ifdef EX30_WIDE_MAP
#include "map_receiver.h"
#endif

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *const DEVICE_NAME = "EX30 GPS";
static const char *const TAG = "gps_ble";
static const ble_uuid128_t service_uuid =
    BLE_UUID128_INIT(0x97, 0x42, 0x1d, 0x44, 0xac, 0xc6, 0x8a, 0x9a,
                     0x46, 0x44, 0x8c, 0xa0, 0x01, 0x80, 0x4b, 0x65);
static const ble_uuid128_t receiver_uuid =
    BLE_UUID128_INIT(0x97, 0x42, 0x1d, 0x44, 0xac, 0xc6, 0x8a, 0x9a,
                     0x46, 0x44, 0x8c, 0xa0, 0x02, 0x80, 0x4b, 0x65);
#ifdef EX30_WIDE_MAP
static const ble_uuid128_t map_uuid =
    BLE_UUID128_INIT(0x97, 0x42, 0x1d, 0x44, 0xac, 0xc6, 0x8a, 0x9a,
                     0x46, 0x44, 0x8c, 0xa0, 0x03, 0x80, 0x4b, 0x65);
#endif
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static gps_receiver_state_t receiver;
static uint8_t address_type;

#ifdef EX30_GX784
#include <string.h>
#include "remote.h"
#include "gx_clock.h"
static const ble_uuid128_t control_uuid =
    BLE_UUID128_INIT(0x97, 0x42, 0x1d, 0x44, 0xac, 0xc6, 0x8a, 0x9a,
                     0x46, 0x44, 0x8c, 0xa0, 0x04, 0x80, 0x4b, 0x65);
static gx_command_t pending;
static gx_status_t reported;
static gx_clock_t clock_mailbox;
static bool extended, clock_pending, traffic_client;
static struct ble_npl_callout phone_watch;
static bool watch_initialized, watch_running;
static uint16_t phone_handle=BLE_HS_CONN_HANDLE_NONE;
static int64_t phone_activity;
bool gx_take_clock(gx_clock_t *clock)
{
    portENTER_CRITICAL(&lock);
    bool updated=clock_pending;
    if (updated) *clock=clock_mailbox;
    clock_pending=false;
    portEXIT_CRITICAL(&lock);
    return updated;
}

bool gx_remote_take(gx_command_t *command)
{
    portENTER_CRITICAL(&lock);
    *command=pending;
    pending=(gx_command_t){0};
    bool ok=receiver.authorized && receiver.connected && command->sequence;
    portEXIT_CRITICAL(&lock);
    return ok;
}

void gx_remote_publish(gx_status_t status)
{
    portENTER_CRITICAL(&lock);
    reported=status;
    portEXIT_CRITICAL(&lock);
}

static int control_access(struct ble_gatt_access_ctxt *context)
{
    if (context->op==BLE_GATT_ACCESS_OP_READ_CHR) {
        uint8_t bytes[GX_STATUS_SIZE+1+TR_REPORT_SIZE];
        portENTER_CRITICAL(&lock);
        gx_status_t status=reported;
        bool extra=extended;
        portEXIT_CRITICAL(&lock);
        gx_encode(status,bytes);
        bytes[GX_STATUS_SIZE]=status.angle;
        size_t count=GX_STATUS_SIZE+extra;
        if (traffic_client && extra) {
            vlink_traffic_status(bytes+count);
            count+=TR_REPORT_SIZE;
        }
        return os_mbuf_append(context->om,bytes,count)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (context->op!=BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    if (OS_MBUF_PKTLEN(context->om)==GX_CLOCK_SIZE) {
        uint8_t packet[GX_CLOCK_SIZE];
        gx_clock_t stamp;
        if (ble_hs_mbuf_to_flat(context->om,packet,sizeof packet,NULL)!=0 ||
            !gx_parse_clock(packet,sizeof packet,esp_timer_get_time(),&stamp))
            return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
        portENTER_CRITICAL(&lock);
        bool first_sync=!extended;
        clock_mailbox=stamp;
        clock_pending=extended=true;
        portEXIT_CRITICAL(&lock);
        if (first_sync) ESP_LOGI(TAG,"R3 phone time synchronized");
        return 0;
    }
    uint8_t bytes[GX_COMMAND_SIZE];
    gx_command_t command;
    if (OS_MBUF_PKTLEN(context->om)!=sizeof bytes ||
        ble_hs_mbuf_to_flat(context->om,bytes,sizeof bytes,NULL)!=0)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    // Explicit capability handshake keeps 9- and 10-byte readers compatible.
    if (extended && !memcmp(bytes,(uint8_t[]){0x52,2,0,0,0,0},GX_COMMAND_SIZE)) {
        ESP_LOGI(TAG,"Phone negotiated 30 s traffic report");
        traffic_client=true;
        return 0;
    }
    if (!gx_parse(bytes,sizeof bytes,&command) ||
        (command.operation==GX_TRAFFIC && !traffic_client)) return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    portENTER_CRITICAL(&lock);
    bool busy=pending.sequence!=0;
    if (!busy) pending=command;
    portEXIT_CRITICAL(&lock);
    return busy?BLE_ATT_ERR_INSUFFICIENT_RES:0;
}
#endif

void ble_store_config_init(void);

gps_receiver_state_t gps_receiver_read(void)
{
    portENTER_CRITICAL(&lock);
    const gps_receiver_state_t copy = receiver;
    portEXIT_CRITICAL(&lock);
    return copy;
}

static void reset_link(bool connected)
{
#ifdef EX30_GX784
    // Losing the controlling phone cancels an active test, never starts one.
    vlink_traffic_request(false);
#endif
#ifdef EX30_WIDE_MAP
    wide_map_clear();
#endif
    portENTER_CRITICAL(&lock);
#ifdef EX30_GX784
    extended=traffic_client=false;
    pending=(gx_command_t){0};
#endif
    receiver = (gps_receiver_state_t){
        .connected = connected,
        .theme_revision = receiver.theme_revision,
        .day_requested = receiver.day_requested,
    };
    portEXIT_CRITICAL(&lock);
}

static int on_write(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *context,
                    void *argument)
{
    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(connection, &desc) != 0 ||
#ifdef EX30_VLINK
        desc.role != BLE_GAP_ROLE_SLAVE || desc.sec_state.key_size != 16 ||
#endif
        !desc.sec_state.encrypted || !desc.sec_state.authenticated) {
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }

#ifdef EX30_GX784
    if (connection!=phone_handle) return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    phone_activity=esp_timer_get_time();
#endif
#ifdef EX30_WIDE_MAP
    if (ble_uuid_cmp(context->chr->uuid, &map_uuid.u) == 0) return wide_map_write(context->om);
#endif
#ifdef EX30_GX784
    if (ble_uuid_cmp(context->chr->uuid,&control_uuid.u)==0) return control_access(context);
#endif
    uint8_t bytes[GPS_PACKET_SIZE];
    if (OS_MBUF_PKTLEN(context->om) != sizeof(bytes) ||
        ble_hs_mbuf_to_flat(context->om, bytes, sizeof(bytes), NULL) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
#ifdef EX30_GX784
    // A bonded phone may still have the old two-characteristic service cached.
    // Announce the schema change only when asked by an authenticated client.
    if (bytes[0]==0x52 && bytes[1]==1 && !(bytes[2]|bytes[3]|bytes[4]|bytes[5])) {
        ble_svc_gatt_changed(1,0xffff);
        return 0;
    }
#endif
    bool day;
    if (gps_theme_parse(bytes, sizeof(bytes), &day)) {
        portENTER_CRITICAL(&lock);
#ifdef EX30_GX784
        clock_pending=false;
#endif
        receiver.day_requested = day;
        ++receiver.theme_revision;
        portEXIT_CRITICAL(&lock);
        return 0;
    }

    gps_sample_t sample;
    if (!gps_packet_parse(bytes, sizeof(bytes), &sample)) {
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }

    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    receiver.sample = sample;
    receiver.received_us = now;
    if (sample.speed_valid && !sample.estimated) {
        receiver.last_measured_us = now;
    }
    portEXIT_CRITICAL(&lock);
    return 0;
}

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &receiver_uuid.u,
                .access_cb = on_write,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_WRITE_AUTHEN,
                .min_key_size = 16,
            },
#ifdef EX30_WIDE_MAP
            {
                .uuid = &map_uuid.u,
                .access_cb = on_write,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP |
                         BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN,
                .min_key_size = 16,
            },
#endif
#ifdef EX30_GX784
            {
                .uuid = &control_uuid.u,
                .access_cb = on_write,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN,
                .min_key_size = 16,
            },
#endif
            {0},
        },
    },
    {0},
};

static int on_gap_event(struct ble_gap_event *event, void *argument);

static void advertise(void)
{
    const ble_uuid128_t uuids[] = {service_uuid};
    const struct ble_hs_adv_fields advertisement = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids128 = uuids,
        .num_uuids128 = 1,
        .uuids128_is_complete = 1,
    };
    const struct ble_hs_adv_fields scan_response = {
        .name = (const uint8_t *)DEVICE_NAME,
        .name_len = sizeof("EX30 GPS") - 1,
        .name_is_complete = 1,
    };
    const struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    int status = ble_gap_adv_set_fields(&advertisement);
    if (status == 0) {
        status = ble_gap_adv_rsp_set_fields(&scan_response);
    }
    if (status == 0) {
        status = ble_gap_adv_start(address_type, NULL, BLE_HS_FOREVER, &params, on_gap_event, NULL);
    }
    if (status != 0) {
        ESP_LOGE(TAG, "Advertising setup failed (%d)", status);
    } else {
        ESP_LOGI(TAG, "Advertising EX30 GPS");
    }
}

#ifdef EX30_GX784
// All callbacks run on the NimBLE host queue. Never tear down the MC+ central link.
static void check_phone(struct ble_npl_event *event)
{
    (void)event;
    if (!watch_running) return;
    if (phone_handle!=BLE_HS_CONN_HANDLE_NONE) {
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(phone_handle,&desc)!=0 || desc.role!=BLE_GAP_ROLE_SLAVE) {
            phone_handle=BLE_HS_CONN_HANDLE_NONE;
            reset_link(false);
        } else if (esp_timer_get_time()-phone_activity>90000000LL) {
            ESP_LOGW(TAG,"Idle phone session, release phone slot");
            if (!ble_gap_terminate(phone_handle,BLE_ERR_REM_USER_CONN_TERM))
                phone_activity=esp_timer_get_time();
        }
    }
    if (phone_handle==BLE_HS_CONN_HANDLE_NONE && !ble_gap_adv_active()) advertise();
    ble_npl_callout_reset(&phone_watch,ble_npl_time_ms_to_ticks32(2000));
}
#endif

static int on_gap_event(struct ble_gap_event *event, void *argument)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
#ifdef EX30_GX784
        if (event->connect.status==0) {
            phone_handle=event->connect.conn_handle;
            phone_activity=esp_timer_get_time();
        }
#endif
        reset_link(event->connect.status == 0);
        if (event->connect.status != 0) {
            advertise();
        } else {
            const int status = ble_gap_security_initiate(event->connect.conn_handle);
            if (status != 0 && status != BLE_HS_EALREADY) {
                ble_gap_terminate(event->connect.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            }
        }
        return 0;
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
        const uint16_t handle = event->passkey.conn_handle;
        if (event->passkey.params.action != BLE_SM_IOACT_DISP) {
            ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
            return 0;
        }
        struct ble_sm_io input = {.action = BLE_SM_IOACT_DISP, .passkey = esp_random() % 1000000};
        portENTER_CRITICAL(&lock);
        receiver.passkey = input.passkey;
        receiver.passkey_visible = true;
        portEXIT_CRITICAL(&lock);
        if (ble_sm_inject_io(handle, &input) != 0) {
            ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
        }
        return 0;
    }
    case BLE_GAP_EVENT_ENC_CHANGE: {
        const uint16_t handle = event->enc_change.conn_handle;
        struct ble_gap_conn_desc desc;
        const bool authorized = event->enc_change.status == 0 &&
            ble_gap_conn_find(handle, &desc) == 0 &&
#ifdef EX30_VLINK
            desc.role == BLE_GAP_ROLE_SLAVE && desc.sec_state.key_size == 16 &&
#endif
            desc.sec_state.encrypted && desc.sec_state.authenticated;
        portENTER_CRITICAL(&lock);
        receiver.authorized = authorized;
        receiver.passkey_visible = false;
        receiver.passkey = 0;
        portEXIT_CRITICAL(&lock);
        if (!authorized) {
            reset_link(true);
            ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
        } else {
            ESP_LOGI(TAG, "GPS sender authenticated");
#ifdef EX30_WIDE_MAP
            // Prefer short BLE connection intervals for the map's larger writes.
            const struct ble_gap_upd_params params = {
                .itvl_min = 12, .itvl_max = 24, .latency = 0, .supervision_timeout = 400,
            };
            ble_gap_update_params(handle, &params);
            ble_gap_set_data_len(handle, 251, 2120);
#endif
        }
        return 0;
    }
#ifdef EX30_WIDE_MAP
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "Negotiated ATT MTU %u", event->mtu.value);
        return 0;
#endif
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) != 0 ||
            ble_store_util_delete_peer(&desc.peer_id_addr) != 0) {
            return BLE_GAP_REPEAT_PAIRING_IGNORE;
        }
        // The next attempt must authenticate again using a new screen passkey.
        reset_link(true);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_DISCONNECT:
#ifdef EX30_GX784
        if (event->disconnect.conn.conn_handle!=phone_handle) return 0;
        phone_handle=BLE_HS_CONN_HANDLE_NONE;
#endif
        reset_link(false);
        ESP_LOGI(TAG, "GPS sender disconnected");
        advertise();
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
#ifdef EX30_GX784
        if (phone_handle!=BLE_HS_CONN_HANDLE_NONE || ble_gap_adv_active()) return 0;
#endif
        advertise();
        return 0;
    default:
        return 0;
    }
}

static void on_reset(int reason)
{
#ifdef EX30_GX784
    phone_handle=BLE_HS_CONN_HANDLE_NONE;
    watch_running=false;
    if (watch_initialized) ble_npl_callout_stop(&phone_watch);
#endif
#ifdef EX30_VLINK
    vlink_reset();
#endif
    reset_link(false);
    ESP_LOGW(TAG, "BLE host reset (%d)", reason);
}

static void on_sync(void)
{
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &address_type) != 0) {
        ESP_LOGE(TAG, "BLE address unavailable");
        return;
    }
    advertise();
#ifdef EX30_GX784
    if (!watch_initialized) {
        ble_npl_callout_init(&phone_watch,nimble_port_get_dflt_eventq(),check_phone,NULL);
        watch_initialized=true;
    }
    watch_running=true;
    ble_npl_callout_reset(&phone_watch,ble_npl_time_ms_to_ticks32(2000));
#endif
#ifdef EX30_VLINK
    vlink_ready(address_type);
#endif
}

static void host_task(void *argument)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t gps_receiver_start(void)
{
    const esp_err_t status = nimble_port_init();
    if (status != ESP_OK) {
        return status;
    }
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
#ifdef EX30_VLINK
    // IDF 5.5.4 drops unencrypted peer notifications at global levels >= 2.
    // Use the stack default even with a cached 0.5.1 sdkconfig. Phone data
    // requires SC, MITM and authenticated writes independently of this setting.
    ble_hs_cfg.sm_sec_lvl = 0;
    ble_hs_cfg.sm_sc_only = 1;
#endif
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();

    if (ble_gatts_count_cfg(services) != 0 || ble_gatts_add_svcs(services) != 0 ||
        ble_svc_gap_device_name_set(DEVICE_NAME) != 0) {
        return ESP_FAIL;
    }
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}
