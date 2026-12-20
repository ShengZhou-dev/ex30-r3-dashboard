#include "wide_cluster.h"
#include "controls.h"
#include "gx_clock.h"
#include "vlink.h"
#include "dashboard_state.h"
#include "map_receiver.h"
#include "driver/gpio.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "nvs.h"

#define TAG "ex30_gx"
static void *buffers[3];
static uint16_t *frame;
static nvs_handle_t prefs;

static void save(const char *name,uint8_t value)
{
    if (prefs && (nvs_set_u8(prefs,name,value)!=ESP_OK || nvs_commit(prefs)!=ESP_OK))
        ESP_LOGW(TAG,"Could not save %s",name);
}

static void present(esp_lcd_panel_handle_t panel,const cluster_t *ui,
                    const speed_history_t *history,bool clockwise)
{
    static unsigned index;
    render(frame,ui,history);
    index=(index+1)%3;
    gx_rotate(frame,buffers[index],clockwise,ui->brightness);
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel,0,0,HEIGHT,WIDTH,buffers[index]));
}

void wide_cluster_run(esp_lcd_panel_handle_t panel,bool clockwise,esp_err_t (*start_radio)(void))
{
    // Same NVS namespace as the original GX V0.4. Never erase the phone bonds.
    esp_err_t status=nvs_flash_init();
    uint8_t day=0,level=100,angle=0;
    gx_clock_t clock={0};
    vlink_peer_t peer={0};
    if (status==ESP_OK && nvs_open("dashboard",NVS_READWRITE,&prefs)==ESP_OK) {
        nvs_get_u8(prefs,"day",&day);
        nvs_get_u8(prefs,"level",&level);
        nvs_get_u8(prefs,"angle",&angle);
        size_t bytes=sizeof peer;
        if (nvs_get_blob(prefs,"mc_peer",&peer,&bytes)!=ESP_OK || bytes!=sizeof peer)
            peer=(vlink_peer_t){0};
    }
    vlink_restore(&peer);
    if (level<25 || level>100 || level%25) level=100;
    ESP_ERROR_CHECK(esp_lcd_dpi_panel_get_frame_buffer(panel,3,&buffers[0],&buffers[1],&buffers[2]));
    frame=heap_caps_malloc(WIDTH*HEIGHT*sizeof(*frame),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(frame ? ESP_OK : ESP_ERR_NO_MEM);
    const gpio_config_t key_config={.pin_bit_mask=1ULL<<GPIO_NUM_35,.mode=GPIO_MODE_INPUT,
        .pull_up_en=GPIO_PULLUP_ENABLE,.intr_type=GPIO_INTR_DISABLE};
    ESP_ERROR_CHECK(gpio_config(&key_config));
    gx_key_t key={0};
    cluster_t ui={.angle=angle==1,.page=GX_FIRST_PAGE,.brightness=level,.phone.day=!!day};
    ESP_LOGI(TAG,"Drive view restored: %s",ui.angle?"front":"rear");
    speed_history_t history={0};
    wide_map_init();
    uint16_t sequence=0;
    uint8_t result=GX_OK;
    gx_remote_publish(gx_snapshot(&ui,sequence,result));
    present(panel,&ui,&history,clockwise);
    ESP_LOGI(TAG,"First 1280x400 dashboard frame presented, page=%d clockwise=%d BOOT GPIO35",
             ui.page,clockwise);
    if (status==ESP_OK) status=start_radio();
    if (status==ESP_OK) status=gps_receiver_start();
    if (status!=ESP_OK) ESP_LOGE(TAG,"BLE startup: %s",esp_err_to_name(status));

    uint32_t theme=0,version=0;
    int64_t last=0;
    bool dirty=true;
    for (;;) {
        int64_t now=esp_timer_get_time();
        action_t a=gx_key_update(&key,gpio_get_level(GPIO_NUM_35)==0,now/1000);
        if (a==CONNECT && ui.link>=IDLE) vlink_toggle();
        if (a==DIM) {
            ui.brightness=ui.brightness<=25?100:ui.brightness-25;
            save("level",ui.brightness);
        }
        gps_receiver_state_t input=gps_receiver_read();
        if (input.theme_revision!=theme) {
            theme=input.theme_revision;
            clock.mode=3;
            if (!!day!=input.day_requested) { day=input.day_requested; save("day",day); }
        }
        bool updated=gx_take_clock(&clock);
        uint32_t minute=gx_local_minute(clock,now);
        if (updated || minute!=ui.local_minute) {
            ui.local_minute=minute;
            bool light=gx_daylight(clock,minute,!!day);
            if (!!day!=light) { day=light; save("day",day); }
            dirty=true;
        }
        dashboard_state_t phone=dashboard_state(input,!!day,now);
        vehicle_t car;
        link_info_t info;
        link_t link=vlink_read(&car,now/1000,&info);
        if (vlink_take_change(&peer)) {
            if (!prefs || nvs_set_blob(prefs,"mc_peer",&peer,sizeof peer)!=ESP_OK ||
                nvs_commit(prefs)!=ESP_OK)
                ESP_LOGW(TAG,"Could not persist MC+ preference");
            else ESP_LOGI(TAG,"MC+ auto reconnect %s",peer.version?"enabled":"disabled");
        }
        if (status!=ESP_OK) link=RADIO_FAIL;
        bool changed=speed_history_update(&history,select_speed(phone,&car),now/1000000);

        uint32_t rev;
        unsigned age;
        ui.map=wide_map_read(!!day,&age,&rev,&ui.disabled);
        ui.position=wide_map_last_info();
        if (a!=NONE || !dashboard_state_equal(ui.phone,phone) || link!=ui.link ||
            info.progress!=ui.info.progress ||
            (ui.page==MAP && (rev!=version || age!=ui.age)) || (ui.page==HISTORY && changed))
            dirty=true;
        for (unsigned i=0;i<METRIC_COUNT;i++)
            if (!!car.at[i]!=!!ui.car.at[i] || car.value[i]!=ui.car.value[i]) dirty=true;
        ui.phone=phone;
        ui.car=car;
        ui.link=link;
        ui.info=info;
        ui.age=age;
        version=rev;
        if (gx_page_update(&ui,a)) dirty=true;
        gx_command_t cmd;
        if (gx_remote_take(&cmd)) {
            sequence=cmd.sequence;
            unsigned old_level=ui.brightness;
            bool old_angle=ui.angle;
            result=gx_apply(&ui,cmd);
            if (result==GX_OK && cmd.operation==GX_TRAFFIC)
                vlink_traffic_request(cmd.value==1);
            if (result==GX_OK && cmd.operation==GX_ADAPTER) vlink_request(cmd.value==1);
            if (ui.angle!=old_angle) save("angle",ui.angle);
            if (old_level!=ui.brightness) save("level",ui.brightness);
            ESP_LOGI(TAG,"Phone control %u target %u result %u",cmd.operation,cmd.value,result);
            dirty=true;
        }
        gx_remote_publish(gx_snapshot(&ui,sequence,result));
        if (a!=NONE) ESP_LOGI(TAG,"BOOT action %d page %d energy %d level %u",a,ui.page,ui.energy,ui.brightness);
        if (dirty && now-last>=80000) {
            present(panel,&ui,&history,clockwise);
            last=now;
            dirty=false;
        }
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}
