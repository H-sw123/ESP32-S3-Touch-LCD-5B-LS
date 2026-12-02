#include "waveshare_touch_recovery.h"
#include "waveshare_hw.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "ws_touch";
enum { FAILURE_LIMIT = 3, RETRY_US = 5000000, GT911_OTHER_ADDRESS = 0x14 };

static esp_err_t product_id(ws_touch_guard_t *guard, uint8_t address, uint8_t id[4])
{
    const uint8_t reg[] = {0x81, 0x40};
    memset(id, 0, 4);
    esp_err_t ret = guard->transfer(address, reg, sizeof(reg), id, 4);
    if (ret == ESP_OK && (memcmp(id, "911", 3) || (id[3] && id[3] != '0')))
        ret = ESP_ERR_INVALID_RESPONSE;
    return ret;
}

static esp_err_t recover(ws_touch_guard_t *guard)
{
    uint8_t expected = 0, actual = 0, id[4];
    esp_err_t expander = ws_expander_snapshot(&expected, &actual);
    ++guard->attempts;
    ESP_LOGW(TAG, "Recovery #%u: SDA=%d SCL=%d, CH422G=%s expected=0x%02x actual=0x%02x (actual valid only on ESP_OK)",
             guard->attempts, gpio_get_level(WS_I2C_SDA), gpio_get_level(WS_I2C_SCL),
             esp_err_to_name(expander), expected, actual);
    esp_err_t primary = product_id(guard, WS_TOUCH_ADDRESS, id);
    ESP_LOGW(TAG, "GT911 address 0x%02x: %s, ID=%02x %02x %02x %02x",
             WS_TOUCH_ADDRESS, esp_err_to_name(primary), id[0], id[1], id[2], id[3]);
    if (primary != ESP_OK) {
        esp_err_t alternate = product_id(guard, GT911_OTHER_ADDRESS, id);
        ESP_LOGW(TAG, "GT911 alternate 0x14: %s, ID=%02x %02x %02x %02x",
                 esp_err_to_name(alternate), id[0], id[1], id[2], id[3]);
    }
    esp_err_t ret = ws_expander_touch_reset();
    if (ret == ESP_OK) ret = product_id(guard, WS_TOUCH_ADDRESS, id);
    return ret;
}

esp_err_t ws_touch_prepare(ws_i2c_transfer_t transfer)
{
    if (!transfer) return ESP_ERR_INVALID_ARG;
    ws_touch_guard_t guard = {.transfer = transfer};
    uint8_t id[4];
    esp_err_t ret = product_id(&guard, WS_TOUCH_ADDRESS, id);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Startup GT911 check failed (%s); diagnosing and resetting touch once", esp_err_to_name(ret));
        ret = recover(&guard);
    }
    if (ret == ESP_OK) ESP_LOGI(TAG, "Startup GT911 ID verified at 0x%02x; ready for driver initialization", WS_TOUCH_ADDRESS);
    else ESP_LOGE(TAG, "Startup GT911 still unavailable: %s; check touch power, reset and cable", esp_err_to_name(ret));
    return ret;
}

esp_err_t ws_touch_guard_read(ws_touch_guard_t *guard,
                             esp_err_t (*read)(void *), void *context)
{
    if (!guard || !guard->transfer || !read) return ESP_ERR_INVALID_ARG;
    if (esp_timer_get_time() < guard->retry_at_us) return ESP_ERR_TIMEOUT;
    if (guard->failures >= FAILURE_LIMIT) {
        esp_err_t ret = recover(guard);
        /* Identity alone is insufficient: require an actual coordinate/status
         * read through the original driver before resuming normal polling. */
        if (ret == ESP_OK) ret = read(context);
        if (ret == ESP_OK) {
            guard->failures = 0;
            guard->retry_at_us = 0;
            ESP_LOGI(TAG, "GT911 recovered at 0x%02x; normal polling resumed", WS_TOUCH_ADDRESS);
        } else {
            guard->retry_at_us = esp_timer_get_time() + RETRY_US;
            ESP_LOGE(TAG, "GT911 recovery failed: %s; retry in 5 s", esp_err_to_name(ret));
        }
        return ret;
    }
    esp_err_t ret = read(context);
    if (ret == ESP_OK) guard->failures = 0;
    else if (++guard->failures == FAILURE_LIMIT) {
        ESP_LOGW(TAG, "3 consecutive touch reads failed (%s); scheduling reset/address recovery", esp_err_to_name(ret));
    }
    return ret;
}
