#pragma once

#include "esp_lcd_panel_ops.h"

/* Enter after the BSP initializes a native 400x1280 RGB565 DPI panel (CPU copy,
 * use_dma2d=false) before starting NimBLE. The radio callback starts the board-specific HCI controller. */
void wide_cluster_run(esp_lcd_panel_handle_t panel, bool clockwise, esp_err_t (*start_radio)(void));
