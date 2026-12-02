#include <assert.h>
#include <stdlib.h>
#include "esp_log.h"
#include "waveshare_board.h"
#include "waveshare_hw.h"
#include "esp_lv_adapter.h"
#include "test_ui.h"
#include "board_tests.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static dev_lcd_touch_handles_t *board_touch;
/* Observe the public LVGL event; Adapter still owns flush and all buffers. */
static void check_flush_area(lv_event_t *event)
{
    const lv_area_t *area = lv_event_get_param(event);
    if (!area || area->x1 < 0 || area->y1 < 0 ||
        area->x2 < area->x1 || area->y2 < area->y1 ||
        area->x2 >= WS_WIDTH || area->y2 >= WS_HEIGHT) {
        if (area) {
            ESP_LOGE("display_guard", "Invalid flush area (%d,%d)-(%d,%d), display %dx%d",
                (int)area->x1, (int)area->y1, (int)area->x2, (int)area->y2,
                WS_WIDTH, WS_HEIGHT);
        }
        /* Do not let an invalid rectangle reach Adapter's framebuffer memcpy. */
        abort();
    }
}

static esp_err_t touch_read(void *context, uint16_t reg, uint8_t *data, size_t length)
{
    return esp_lcd_panel_io_rx_param(context, reg, data, length);
}
static esp_err_t touch_write(void *context, uint16_t reg, const uint8_t *data, size_t length)
{
    return esp_lcd_panel_io_tx_param(context, reg, data, length);
}
static void touch_delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
static void touch_print(void *context, const char *line)
{
    (void)context;
    ESP_LOGI("ws_touch_dump", "%s", line);
}
static esp_err_t touch_operation(bool apply, ws_touch_config_status_t *status)
{
    if (!board_touch) return ESP_ERR_INVALID_STATE;
    esp_err_t ret = esp_lv_adapter_lock(1000);
    if (ret != ESP_OK) return ret;
    /* Exclude adapter touch polling across the complete configuration update. */
    ws_touch_config_io_t io = {.context = board_touch->io_handle,
        .read = touch_read, .write = touch_write, .delay_ms = touch_delay};
    ret = ws_touch_configure(&io, apply, status);
    esp_lv_adapter_unlock();
    return ret;
}

void app_main(void)
{
    dev_display_lcd_handles_t *lcd;
    dev_lcd_touch_handles_t *touch;
    ESP_ERROR_CHECK(waveshare_board_init(&lcd, &touch));
    board_touch = touch;
    /* No LVGL input polling or automatic commands exist yet. */
    if (touch) {
        ws_touch_config_io_t io = {.context = touch->io_handle, .read = touch_read,
            .write = touch_write, .delay_ms = touch_delay};
        esp_err_t ret = ws_touch_startup(&io, touch_print, NULL);
        if (ret != ESP_OK) ESP_LOGW("ws_touch_dump", "Startup configuration: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGW("ws_touch_dump", "Snapshot skipped: touch initialization failed; no touch handle");
    }
    const esp_lv_adapter_tear_avoid_mode_t mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;
    assert(esp_lv_adapter_get_required_frame_buffer_count(mode, ESP_LV_ADAPTER_ROTATE_0) == WS_FRAMEBUFFERS);
    esp_lv_adapter_config_t adapter = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    ESP_ERROR_CHECK(esp_lv_adapter_init(&adapter));
    esp_lv_adapter_display_config_t display_config = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
        lcd->panel_handle, lcd->io_handle, WS_WIDTH, WS_HEIGHT, ESP_LV_ADAPTER_ROTATE_0);
    display_config.tear_avoid_mode = mode;
    lv_display_t *display = esp_lv_adapter_register_display(&display_config);
    assert(display);
    lv_display_add_event_cb(display, check_flush_area, LV_EVENT_FLUSH_START, NULL);
    if (touch) {
        esp_lv_adapter_touch_config_t input = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(display, touch->touch_handle);
        /* Product glue maps the validated controller range to display pixels. */
        input.scale.x = input.scale.y = 1.0f;
        input.callbacks.custom_touch_read = waveshare_board_read_touch;
        assert(esp_lv_adapter_register_touch(&input));
    }
    ESP_ERROR_CHECK(esp_lv_adapter_start());
    ESP_ERROR_CHECK(esp_lv_adapter_lock(-1));
    ws_ui_create(touch != NULL);
    ws_tests_set_touch_operation(touch_operation);
#if !WS_RS485_ECHO_ONLY
    /* Launch the automatic suite unless the RS485-only diagnostic is selected. */
    ws_tests_auto_request();
#endif
    esp_lv_adapter_unlock();
}
