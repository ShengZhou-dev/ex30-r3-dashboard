#include "map_receiver.h"
#include "wide_render.h"

#include <string.h>
#include "driver/jpeg_decode.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

enum { MAX_JPEG = 65535, MAP_LIFETIME_US = 15000000 };
static SemaphoreHandle_t lock;
static jpeg_decoder_handle_t decoder;
static uint8_t *jpeg;
static uint16_t *pixels;
static size_t pixel_capacity;
static unsigned expected, filled;
static bool pending_day, shown_day, complete, visible, disabled;
static int64_t pending_fix, shown_fix;
static uint32_t revision;
static uint32_t frames_decoded;
#ifdef EX30_HD_MAP
static map_info_t incoming, shown, last_read;
// The display task reads this copy immediately after wide_map_read.
map_info_t wide_map_last_info(void) { return last_read; }
static map_info_t pin_from(uint8_t id,const uint8_t *p)
{
    return (map_info_t){.id=id,.hd=true,.x=p[0]|p[1]<<8,.y=p[2]|p[3]<<8,.radius=p[4]};
}
#endif

void wide_map_init(void)
{
    jpeg_decode_engine_cfg_t config = {.timeout_ms=100};
    jpeg_decode_memory_alloc_cfg_t input = {.buffer_direction=JPEG_DEC_ALLOC_INPUT_BUFFER};
    jpeg_decode_memory_alloc_cfg_t output = {.buffer_direction=JPEG_DEC_ALLOC_OUTPUT_BUFFER};
    size_t capacity;
    lock = xSemaphoreCreateMutex();
    jpeg = jpeg_alloc_decoder_mem(MAX_JPEG, &input, &capacity);
#ifdef EX30_HD_MAP
    pixels = jpeg_alloc_decoder_mem(MAP_HD_WIDTH*MAP_HD_HEIGHT*2, &output, &pixel_capacity);
#else
    pixels = jpeg_alloc_decoder_mem(MAP_WIDTH*MAP_HEIGHT*2, &output, &pixel_capacity);
#endif
    ESP_ERROR_CHECK(lock && jpeg && pixels ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(jpeg_new_decoder_engine(&config, &decoder));
}

void wide_map_clear(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    expected=filled=0;
    frames_decoded=0;
    complete=visible=disabled=false;
    ++revision;
    xSemaphoreGive(lock);
}

int wide_map_write(struct os_mbuf *message)
{
    const unsigned n=OS_MBUF_PKTLEN(message);
    uint8_t bytes[512];
    if (!n || n>sizeof(bytes) || ble_hs_mbuf_to_flat(message,bytes,n,NULL))
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;


    int result=0;
    xSemaphoreTake(lock,portMAX_DELAY);
    int64_t now=esp_timer_get_time();
    if ((bytes[0]==0 || bytes[0]==3) && n==1) {
        expected=filled=0;
        complete=visible=false;
        disabled=bytes[0]==3;
        ++revision;
#ifdef EX30_HD_MAP
    } else if (bytes[0]==4 && n==1) {
        // Acknowledgement declares support for native snapshots + moving pins.
        ESP_LOGI("ex30_map","Native map capability requested");
    } else if (bytes[0]==5 && n==8 && !disabled && bytes[2]<150) {
        map_info_t pin=pin_from(bytes[1],bytes+3);
        int64_t fix=now-(int64_t)bytes[2]*100000;
        if (!map_pin_valid(pin)) result=BLE_ATT_ERR_VALUE_NOT_ALLOWED;
        else if (complete && pin.id==incoming.id) {
            if (fix>=pending_fix) { incoming=pin; pending_fix=fix; }
        } else if (visible && pin.id==shown.id) {
            if (fix>=shown_fix) {
                shown=pin;
                shown_fix=fix;
                ++revision;
            }
        } else result=BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    } else if (!disabled && bytes[0]==6 && n==11 && bytes[3]<150 && bytes[4]<=1 &&
               (bytes[1] || bytes[2]) && map_pin_valid(pin_from(bytes[5],bytes+6))) {
        incoming=pin_from(bytes[5],bytes+6);
        expected=bytes[1] | bytes[2]<<8;
        filled=0;
        complete=false;
        pending_fix=now-(int64_t)bytes[3]*100000;
        pending_day=bytes[4];
#endif
    } else if (!disabled && bytes[0]==1 && n==5 && bytes[3]<150 && bytes[4]<=1 && (bytes[1] || bytes[2])) {
#ifdef EX30_HD_MAP
        incoming=(map_info_t){0};
#endif
        expected=bytes[1] | bytes[2]<<8;
        filled=0;
        complete=false;
        pending_fix=now-(int64_t)bytes[3]*100000;
        pending_day=bytes[4];
    } else if (bytes[0]==2 && n>3 && expected && !complete &&
               filled==(unsigned)(bytes[1] | bytes[2]<<8) && n-3<=expected-filled &&
               now-pending_fix<MAP_LIFETIME_US) {
        memcpy(jpeg+filled,bytes+3,n-3);
        filled+=n-3;
        complete=filled==expected;
    } else {
        expected=filled=0;
        complete=false;
        result=BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }
    xSemaphoreGive(lock);
    return result;
}

/* Only the display task writes decoded pixels. A BLE disconnect invalidates
 * metadata immediately and never modifies a frame while the display copies it. */
const uint16_t *wide_map_read(bool day,unsigned *age_seconds,uint32_t *version,bool *map_disabled)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    int64_t now=esp_timer_get_time();
    if (complete) {
        jpeg_decode_picture_info_t info={0};
        const jpeg_decode_cfg_t config={.output_format=JPEG_DECODE_OUT_FORMAT_RGB565,
            .rgb_order=JPEG_DEC_RGB_ELEMENT_ORDER_BGR,.conv_std=JPEG_YUV_RGB_CONV_STD_BT601};
        uint32_t written=0;
        bool had_map=visible;
        bool valid=pending_day==day && now-pending_fix<MAP_LIFETIME_US &&
            jpeg_decoder_get_info(jpeg,filled,&info)==ESP_OK;
        bool dimensions=info.width==MAP_WIDTH && info.height==MAP_HEIGHT;
#ifdef EX30_HD_MAP
        incoming.hd=info.width==MAP_HD_WIDTH && info.height==MAP_HD_HEIGHT;
        dimensions=incoming.hd || (dimensions && !incoming.id);
        shown=incoming;
#endif
        visible=valid && dimensions &&
            jpeg_decoder_process(decoder,&config,jpeg,filled,(uint8_t *)pixels,pixel_capacity,&written)==ESP_OK &&
            written==info.width*info.height*2;
        if (visible) ++frames_decoded;
        if (visible && (!had_map || frames_decoded<=3 || frames_decoded%12==0)) {
            ESP_LOGI("ex30_gx","Map frame %lu decoded: %ux%u, %u bytes, age %u ms",
                     (unsigned long)frames_decoded,info.width,info.height,filled,(unsigned)((now-pending_fix)/1000));
        } else if (!visible) {
            ESP_LOGW("ex30_gx","Map frame skipped: %u compressed bytes, %lu output bytes",filled,(unsigned long)written);
        }
        shown_day=pending_day;
        shown_fix=pending_fix;
        complete=false;
        expected=filled=0;
        ++revision;
    }
    // Keep the last complete image on this authenticated link. Its GPS age is
    // always rendered, and the display explicitly marks older fixes as stale.
    if (visible && day!=shown_day) {
        visible=false;
        ++revision;
    }
    const uint16_t *map=visible ? pixels : NULL;
#ifdef EX30_HD_MAP
    last_read=visible ? shown : (map_info_t){0};
#endif
    *age_seconds=visible ? (unsigned)((now-shown_fix)/1000000) : 0;
    *map_disabled=disabled;
    *version=revision;
    xSemaphoreGive(lock);
    return map;
}
