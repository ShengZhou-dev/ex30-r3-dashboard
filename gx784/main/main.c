#include "wide_cluster.h"
#include "controls.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_hosted.h"
#include "esp_hosted_misc.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_ldo_regulator.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef GX_P4_STARTUP_WAIT
#include "esp_rom_sys.h"

// ESP32-P4 v3.2: a tight CPU1 poll can interfere with CPU0 clearing the first
// task stack (espressif/esp-idf#19369). Pace reads of the same flag as IDF,
// then let the original startup function initialize CPU1 and its scheduler.
extern volatile UBaseType_t port_xSchedulerRunning[portNUM_PROCESSORS];
extern void gx_idf_start_secondary(void);
void esp_startup_start_app_other_cores(void)
{
    while (!port_xSchedulerRunning[0]) esp_rom_delay_us(10);
    gx_idf_start_secondary();
}
#endif

enum { PANEL_RESET = 26, BACKLIGHT = 30, C5_BOOT = 53 };
static const struct { uint8_t cmd, value, length; uint16_t delay_ms; } init[] = {
#include "nv3051f_init.inc"
};

static esp_err_t start_radio(void)
{
    // Release the C5 boot strap before Hosted pulses its EN on GPIO54.
    ESP_RETURN_ON_ERROR(gpio_set_level(C5_BOOT,1),"ex30_gx","C5 BOOT level");
    ESP_RETURN_ON_ERROR(gpio_set_direction(C5_BOOT,GPIO_MODE_OUTPUT),"ex30_gx","C5 BOOT direction");
    ESP_RETURN_ON_ERROR(esp_hosted_connect_to_slave(),"ex30_gx","C5 SDIO");
    ESP_RETURN_ON_ERROR(esp_hosted_bt_controller_init(),"ex30_gx","C5 BLE controller");
    return esp_hosted_bt_controller_enable();
}

void app_main(void)
{
    ESP_ERROR_CHECK(gpio_set_level(BACKLIGHT,0));
    ESP_ERROR_CHECK(gpio_set_direction(BACKLIGHT,GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(PANEL_RESET,0));
    ESP_ERROR_CHECK(gpio_set_direction(PANEL_RESET,GPIO_MODE_OUTPUT));
    esp_ldo_channel_handle_t phy;
    esp_ldo_channel_config_t power={.chan_id=3,.voltage_mv=2500};
    ESP_ERROR_CHECK(esp_ldo_acquire_channel(&power,&phy));

    esp_lcd_dsi_bus_handle_t bus;
    esp_lcd_dsi_bus_config_t dsi={.bus_id=0,.num_data_lanes=2,.lane_bit_rate_mbps=1000};
    ESP_ERROR_CHECK(esp_lcd_new_dsi_bus(&dsi,&bus));
    esp_lcd_panel_io_handle_t io;
    esp_lcd_dbi_io_config_t dbi={.lcd_cmd_bits=8,.lcd_param_bits=8};
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_dbi(bus,&dbi,&io));
    esp_lcd_panel_handle_t panel;
    esp_lcd_dpi_panel_config_t dpi={
        .dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT,.dpi_clock_freq_mhz=62,
        .in_color_format=LCD_COLOR_FMT_RGB565,.out_color_format=LCD_COLOR_FMT_RGB888,
        .num_fbs=3,.video_timing={
            .h_size=400,.v_size=1280,.hsync_pulse_width=44,.hsync_back_porch=228,.hsync_front_porch=88,
            .vsync_pulse_width=7,.vsync_back_porch=34,.vsync_front_porch=45,
        },
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_dpi(bus,&dpi,&panel));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(PANEL_RESET,1));
    vTaskDelay(pdMS_TO_TICKS(120));
    for (size_t i=0;i<sizeof(init)/sizeof(init[0]);++i) {
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io,init[i].cmd,
                        init[i].length ? &init[i].value : NULL,init[i].length));
        if (init[i].delay_ms) vTaskDelay(pdMS_TO_TICKS(init[i].delay_ms));
    }
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(gpio_set_level(BACKLIGHT,1));
    ESP_LOGI("ex30_gx","EX30 GX R3 V0.5.9 NV3051F 400x1280, 2 lanes, factory timing");
    // Opposite mounting orientation to the original clockwise GX V0.4.
    wide_cluster_run(panel,GX_CLOCKWISE,start_radio);
}
