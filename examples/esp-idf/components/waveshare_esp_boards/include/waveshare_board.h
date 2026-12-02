#pragma once
#include "esp_err.h"
#include "dev_display_lcd.h"
#include "dev_lcd_touch.h"
esp_err_t waveshare_board_init(dev_display_lcd_handles_t **lcd, dev_lcd_touch_handles_t **touch);
/* Adapter's custom read callback; caller owns the LVGL/touch configuration lock.
 * Points are mapped to display coordinates; keep Adapter scale at 1:1. */
esp_err_t waveshare_board_read_touch(esp_lcd_touch_handle_t touch,
    esp_lcd_touch_point_data_t *points, uint8_t *count, uint8_t max_points, void *user_ctx);
