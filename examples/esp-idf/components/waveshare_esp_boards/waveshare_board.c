#include "waveshare_board.h"
#include "waveshare_hw.h"
#include "waveshare_glue.h"
#include "board_tests.h"
#include "esp_board_manager.h"
#include "esp_lcd_touch_gt911.h"
#include "periph_spi.h"
#include "periph_uart.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "esp_lcd_panel_rgb.h"
#include "freertos/semphr.h"
#include "waveshare_touch_recovery.h"

static i2c_master_bus_handle_t control_bus;
static SemaphoreHandle_t transfer_lock;
/* Board-lifetime handles. Removing a temporary device can race another
 * client's transaction and fail, leaking one allocation on every retry. */
static i2c_master_dev_handle_t control_devices[128];

static esp_err_t check_display_memory(esp_lcd_panel_handle_t panel)
{
    _Static_assert(WS_FRAMEBUFFERS == 3, "Update framebuffer diagnostics for this board");
    void *fb[WS_FRAMEBUFFERS];
    const size_t frame_bytes = (size_t)WS_WIDTH * WS_HEIGHT * sizeof(uint16_t);
    ESP_RETURN_ON_ERROR(esp_lcd_rgb_panel_get_frame_buffer(panel, WS_FRAMEBUFFERS,
        &fb[0], &fb[1], &fb[2]), "board", "framebuffer handles");
    ESP_LOGI("board", "Display memory: %dx%d RGB565, PCLK=%d Hz, PSRAM=%d MHz, ECC=%s",
        WS_WIDTH, WS_HEIGHT, WS_PCLK_HZ, CONFIG_SPIRAM_SPEED,
#if CONFIG_SPIRAM_ECC_ENABLE
        "on"
#else
        "off"
#endif
    );
    for (size_t i = 0; i < WS_FRAMEBUFFERS; ++i) {
        ESP_RETURN_ON_FALSE(fb[i] && esp_ptr_external_ram(fb[i]) &&
            esp_ptr_external_ram((uint8_t *)fb[i] + frame_bytes - 1),
            ESP_ERR_INVALID_STATE, "board", "framebuffer %u outside PSRAM", (unsigned)i);
        size_t allocated = heap_caps_get_allocated_size(fb[i]);
        /* End is exclusive. Retain these lines with any subsequent panic log. */
        ESP_LOGI("board", "FB%u [%p, %p), bytes=%u, allocated=%u", (unsigned)i,
            fb[i], (uint8_t *)fb[i] + frame_bytes, (unsigned)frame_bytes, (unsigned)allocated);
        ESP_RETURN_ON_FALSE(allocated >= frame_bytes, ESP_ERR_INVALID_SIZE,
            "board", "framebuffer allocation smaller than display");
    }
    ESP_RETURN_ON_FALSE(heap_caps_check_integrity(MALLOC_CAP_SPIRAM, true),
        ESP_ERR_INVALID_STATE, "board", "PSRAM heap metadata damaged before LVGL startup");
    return ESP_OK;
}

static esp_err_t transfer(uint8_t address, const uint8_t *tx, size_t tx_n, uint8_t *rx, size_t rx_n)
{
    if (address >= 128 || !transfer_lock) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(transfer_lock, portMAX_DELAY);
    i2c_master_dev_handle_t *dev = &control_devices[address];
    i2c_device_config_t cfg = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = address, .scl_speed_hz = 400000};
    esp_err_t ret = *dev ? ESP_OK : i2c_master_bus_add_device(control_bus, &cfg, dev);
    if (ret == ESP_OK) {
        if (rx_n && tx_n) ret = i2c_master_transmit_receive(*dev, tx, tx_n, rx, rx_n, 100);
        else if (rx_n) ret = i2c_master_receive(*dev, rx, rx_n, 100);
        else ret = i2c_master_transmit(*dev, tx, tx_n, 100);
    }
    xSemaphoreGive(transfer_lock);
    return ret;
}

typedef struct {
    esp_lcd_touch_handle_t touch;
    esp_lcd_touch_point_data_t *points;
    uint8_t *count;
    uint8_t max_points;
} touch_read_context_t;

static esp_err_t read_touch_config(void *context, uint16_t reg, uint8_t *data, size_t length)
{
    return esp_lcd_panel_io_rx_param(context, reg, data, length);
}
static void touch_config_delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

static esp_err_t read_touch_points(void *context)
{
    touch_read_context_t *ctx = context;
    ws_touch_config_io_t io = {.context = ctx->touch->io, .read = read_touch_config,
        .delay_ms = touch_config_delay};
    esp_err_t ret = ws_touch_map_prepare(&io);
    if (ret == ESP_OK) ret = esp_lcd_touch_read_data(ctx->touch);
    if (ret == ESP_OK) ret = esp_lcd_touch_get_data(ctx->touch, ctx->points, ctx->count, ctx->max_points);
    for (uint8_t n = 0; ret == ESP_OK && n < *ctx->count; ++n)
        ret = ws_touch_map_point(&ctx->points[n].x, &ctx->points[n].y);
    return ret;
}

esp_err_t waveshare_board_read_touch(esp_lcd_touch_handle_t touch,
    esp_lcd_touch_point_data_t *points, uint8_t *count, uint8_t max_points, void *user_ctx)
{
    (void)user_ctx;
    static ws_touch_guard_t guard = {.transfer = transfer};
    *count = 0;
    touch_read_context_t ctx = {touch, points, count, max_points};
    unsigned attempts = guard.attempts;
    esp_err_t ret = ws_touch_guard_read(&guard, read_touch_points, &ctx);
    if (guard.attempts != attempts) {
        /* A reset may reload the old controller profile. Drop this sample and
         * re-read its range before dispatching the next press. */
        ws_touch_map_invalidate();
        *count = 0;
    }
    if (ret != ESP_OK) *count = 0; /* Never leave a stale press during recovery. */
    return ret;
}
/* Board Manager's documented factory callback binds its named touch to GT911. */
esp_err_t lcd_touch_factory_entry_t(esp_lcd_panel_io_handle_t io,
    const esp_lcd_touch_config_t *cfg, esp_lcd_touch_handle_t *touch)
{
    return esp_lcd_touch_new_i2c_gt911(io, cfg, touch);
}
esp_err_t waveshare_board_init(dev_display_lcd_handles_t **lcd, dev_lcd_touch_handles_t **touch)
{
    ESP_RETURN_ON_ERROR(esp_board_manager_init(), "board", "manager");
    ESP_RETURN_ON_ERROR(esp_board_manager_get_periph_handle("i2c_control", (void **)&control_bus), "board", "i2c");
    transfer_lock = xSemaphoreCreateMutex();
    if (!transfer_lock) return ESP_ERR_NO_MEM;
    ESP_RETURN_ON_ERROR(ws_product_reset(transfer), "board", "reset sequence");
    periph_spi_handle_t *spi;
    periph_uart_handle_t *uart;
    ESP_RETURN_ON_ERROR(esp_board_manager_get_periph_handle("spi_storage_eth", (void **)&spi), "board", "SPI");
    ESP_RETURN_ON_ERROR(esp_board_manager_get_periph_handle("uart_rs485", (void **)&uart), "board", "UART");
    /* Complete first-time Wi-Fi/NVS setup before RGB DMA or LVGL can access PSRAM.
     * Automatic test commands are queued later, after the UI has been created. */
    ESP_RETURN_ON_ERROR(ws_tests_start(spi->spi_port, uart->uart_num, transfer, ws_expander_set_pin), "board", "tests");
    ESP_RETURN_ON_ERROR(esp_board_manager_init_device_by_name("display_lcd"), "board", "LCD");
    ESP_RETURN_ON_ERROR(esp_board_manager_get_device_handle("display_lcd", (void **)lcd), "board", "LCD handle");
    ESP_RETURN_ON_ERROR(check_display_memory((*lcd)->panel_handle), "board", "display memory");
    /* A failed touch does not prevent the panel from showing diagnosis. */
    *touch = NULL;
    esp_err_t touch_ret = esp_board_manager_init_device_by_name("lcd_touch");
    if (touch_ret != ESP_OK) {
        /* No handle means Adapter polling cannot trigger the runtime guard.
         * Failed BM initialization releases its temporary I2C/driver resources. */
        ESP_LOGW("board", "Touch initialization failed (%s); checking startup recovery", esp_err_to_name(touch_ret));
        touch_ret = ws_touch_prepare(transfer);
        if (touch_ret == ESP_OK) touch_ret = esp_board_manager_init_device_by_name("lcd_touch");
    }
    if (touch_ret == ESP_OK)
        touch_ret = esp_board_manager_get_device_handle("lcd_touch", (void **)touch);
    if (touch_ret != ESP_OK || !*touch) {
        *touch = NULL;
        ESP_LOGE("board", "No touch handle; touch input/configuration unavailable (init=%s)", esp_err_to_name(touch_ret));
    }
    ESP_RETURN_ON_ERROR(ws_expander_set_pin(WS_EX_BACKLIGHT, true), "board", "backlight");
    return ESP_OK;
}
