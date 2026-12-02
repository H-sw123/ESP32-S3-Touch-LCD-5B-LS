#include "waveshare_expander.h"
#include "waveshare_glue.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "ws_ch422g";
static SemaphoreHandle_t lock;
static ws_i2c_transfer_t bus_transfer;
static uint8_t output_state;
static bool initialized;
static const uint8_t owned_mask = (1U << WS_EX_TOUCH_RESET) | (1U << WS_EX_BACKLIGHT) |
    (1U << WS_EX_LCD_RESET) | (1U << WS_EX_SD_CS) | (1U << WS_EX_ETH_RESET);

static esp_err_t write_byte(uint8_t address, uint8_t value)
{
    return bus_transfer(address, &value, 1, NULL, 0);
}
esp_err_t ws_expander_init(ws_i2c_transfer_t transfer)
{
    if (!transfer) return ESP_ERR_INVALID_ARG;
    if (!lock) lock = xSemaphoreCreateMutex(); /* Startup only; no live reinitialization. */
    if (!lock) return ESP_ERR_NO_MEM;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (initialized) {
        xSemaphoreGive(lock);
        return ESP_ERR_INVALID_STATE;
    }
    bus_transfer = transfer;
    /* Startup state: SD deselected, LCD/touch/ETH held in reset, backlight off. */
    uint8_t initial = 1U << WS_EX_SD_CS;
    esp_err_t ret = write_byte(WS_CH422_CONFIG_ADDR, WS_CH422_OUTPUT_MODE);
    if (ret == ESP_OK) ret = write_byte(WS_CH422_OUTPUT_ADDR, initial);
    if (ret == ESP_OK) {
        output_state = initial;
        initialized = true;
        ESP_LOGI(TAG, "Initial outputs=0x%02x", output_state);
    }
    xSemaphoreGive(lock);
    return ret;
}
esp_err_t ws_expander_update(uint8_t mask, uint8_t value)
{
    if (!mask || (mask & ~owned_mask)) return ESP_ERR_INVALID_ARG;
    if (!lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!initialized) { xSemaphoreGive(lock); return ESP_ERR_INVALID_STATE; }
    uint8_t next = (output_state & (uint8_t)~mask) | (value & mask);
    esp_err_t ret = write_byte(WS_CH422_OUTPUT_ADDR, next);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Outputs 0x%02x -> 0x%02x (mask=0x%02x)", output_state, next, mask);
        output_state = next;
    } else {
        /* A bus failure can leave the physical write uncertain. Keep the last
         * accepted state; the next check restores it rather than guessing. */
        ESP_LOGE(TAG, "Write 0x%02x failed (%s); retained=0x%02x", next, esp_err_to_name(ret), output_state);
    }
    xSemaphoreGive(lock);
    return ret;
}
esp_err_t ws_expander_set_pin(unsigned pin, bool high)
{
    if (pin > 7) return ESP_ERR_INVALID_ARG;
    uint8_t bit = 1U << pin;
    return ws_expander_update(bit, high ? bit : 0);
}
esp_err_t ws_expander_check(void)
{
    if (!lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!initialized) { xSemaphoreGive(lock); return ESP_ERR_INVALID_STATE; }
    uint8_t actual;
    esp_err_t ret = bus_transfer(WS_CH422_INPUT_ADDR, NULL, 0, &actual, 1);
    if (ret == ESP_OK && ((actual ^ output_state) & owned_mask)) {
        ESP_LOGW(TAG, "IO mismatch: expected=0x%02x actual=0x%02x; restoring outputs", output_state, actual);
        ret = write_byte(WS_CH422_CONFIG_ADDR, WS_CH422_OUTPUT_MODE);
        if (ret == ESP_OK) ret = write_byte(WS_CH422_OUTPUT_ADDR, output_state);
        if (ret == ESP_OK) ret = bus_transfer(WS_CH422_INPUT_ADDR, NULL, 0, &actual, 1);
        if (ret == ESP_OK && ((actual ^ output_state) & owned_mask)) ret = ESP_ERR_INVALID_STATE;
        if (ret == ESP_OK) ESP_LOGI(TAG, "Restored outputs=0x%02x", actual);
    }
    if (ret != ESP_OK) ESP_LOGE(TAG, "Output check/restore failed: %s", esp_err_to_name(ret));
    xSemaphoreGive(lock);
    return ret;
}

esp_err_t ws_expander_snapshot(uint8_t *expected, uint8_t *actual)
{
    if (!expected || !actual) return ESP_ERR_INVALID_ARG;
    if (!lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    *expected = output_state;
    esp_err_t ret = initialized ? bus_transfer(WS_CH422_INPUT_ADDR, NULL, 0, actual, 1)
                               : ESP_ERR_INVALID_STATE;
    xSemaphoreGive(lock);
    return ret;
}

esp_err_t ws_expander_touch_reset(void)
{
    if (!lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    const uint8_t reset = 1U << WS_EX_TOUCH_RESET;
    if (!initialized || !(output_state & reset)) {
        xSemaphoreGive(lock);
        return ESP_ERR_INVALID_STATE;
    }
    /* Hold this lock through the entire pulse: SD/ETH/backlight updates and
     * the output monitor must not release touch reset halfway through. The
     * temporary low is never saved as the desired output state. */
    esp_err_t ret = write_byte(WS_CH422_OUTPUT_ADDR, output_state & (uint8_t)~reset);
    if (ret == ESP_OK) ret = write_byte(WS_CH422_CONFIG_ADDR, WS_CH422_OUTPUT_MODE);
    vTaskDelay(pdMS_TO_TICKS(20));
    uint8_t actual = 0;
    if (ret == ESP_OK) ret = bus_transfer(WS_CH422_INPUT_ADDR, NULL, 0, &actual, 1);
    if (ret == ESP_OK && (actual & reset)) ret = ESP_ERR_INVALID_STATE;
    /* Drive INT only after reset is asserted, to avoid fighting the live
     * controller's interrupt output. INT low selects the board's 0x5d. */
    if (ret == ESP_OK) ret = gpio_set_level(WS_TOUCH_INT, 0);
    if (ret == ESP_OK) ret = gpio_set_direction(WS_TOUCH_INT, GPIO_MODE_OUTPUT);
    vTaskDelay(pdMS_TO_TICKS(10));
    /* Even an uncertain failed write must attempt to release reset. Preserve
     * the first error so a successful cleanup cannot masquerade as recovery. */
    esp_err_t release = write_byte(WS_CH422_OUTPUT_ADDR, output_state);
    if (ret == ESP_OK) ret = release;
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_err_t input = gpio_set_direction(WS_TOUCH_INT, GPIO_MODE_INPUT);
    if (ret == ESP_OK) ret = input;
    if (ret == ESP_OK) ret = bus_transfer(WS_CH422_INPUT_ADDR, NULL, 0, &actual, 1);
    if (ret == ESP_OK && ((actual ^ output_state) & owned_mask)) ret = ESP_ERR_INVALID_STATE;
    xSemaphoreGive(lock);
    return ret;
}
