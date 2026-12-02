#include <Arduino.h>
#include <waveshare_board_test.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "driver/i2c.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "waveshare_hw.h"
#include "waveshare_glue.h"
#include "board_tests.h"
#include "test_ui.h"
#include "freertos/semphr.h"
#include "waveshare_touch_recovery.h"

#if LVGL_VERSION_MAJOR != 9
#error "Use exactly the pinned LVGL 9 release"
#endif

static esp_panel::board::Board board;
static SemaphoreHandle_t lvgl_gate;

static esp_err_t transfer(uint8_t address, const uint8_t *tx, size_t tx_n, uint8_t *rx, size_t rx_n)
{
    if (tx_n && rx_n) return i2c_master_write_read_device(I2C_NUM_0, address, tx, tx_n, rx, rx_n, pdMS_TO_TICKS(100));
    if (rx_n) return i2c_master_read_from_device(I2C_NUM_0, address, rx, rx_n, pdMS_TO_TICKS(100));
    return i2c_master_write_to_device(I2C_NUM_0, address, tx, tx_n, pdMS_TO_TICKS(100));
}
static esp_err_t touch_read(void *context, uint16_t reg, uint8_t *data, size_t length)
{
    (void)context;
    uint8_t address[] = {uint8_t(reg >> 8), uint8_t(reg)};
    return transfer(WS_TOUCH_ADDRESS, address, sizeof(address), data, length);
}
static esp_err_t touch_write(void *context, uint16_t reg, const uint8_t *data, size_t length)
{
    (void)context;
    uint8_t buffer[188] = {uint8_t(reg >> 8), uint8_t(reg)};
    if (length > sizeof(buffer) - 2) return ESP_ERR_INVALID_ARG;
    memcpy(buffer + 2, data, length);
    return transfer(WS_TOUCH_ADDRESS, buffer, length + 2, nullptr, 0);
}
static void touch_delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
static void touch_print(void *context, const char *line)
{
    (void)context;
    Serial.println(line);
}
static esp_err_t touch_operation(bool apply, ws_touch_config_status_t *status)
{
    if (xSemaphoreTake(lvgl_gate, pdMS_TO_TICKS(1000)) != pdTRUE) return ESP_ERR_TIMEOUT;
    ws_touch_config_io_t io = {nullptr, touch_read, touch_write, touch_delay};
    esp_err_t ret = ws_touch_configure(&io, apply, status);
    xSemaphoreGive(lvgl_gate);
    return ret;
}
static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    // RGB drawBitmap synchronously copies the tile into the RGB framebuffer.
    bool ok = board.getLCD()->drawBitmap(area->x1, area->y1,
        area->x2 - area->x1 + 1, area->y2 - area->y1 + 1, pixels);
    if (!ok) Serial.println("RGB flush failed");
    lv_display_flush_ready(display);
}
static esp_err_t read_touch_points(void *context)
{
    lv_indev_data_t *data = static_cast<lv_indev_data_t *>(context);
    ws_touch_config_io_t io = {nullptr, touch_read, nullptr, touch_delay};
    esp_err_t ret = ws_touch_map_prepare(&io);
    if (ret != ESP_OK) return ret;
    esp_panel::drivers::TouchPoint point;
    int n = board.getTouch()->readPoints(&point, 1, 0);
    if (n < 0) return ESP_FAIL;
    data->state = n > 0 ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (n > 0) {
        uint16_t x = point.x, y = point.y;
        ret = ws_touch_map_point(&x, &y);
        if (ret != ESP_OK) return ret;
        data->point.x = x; data->point.y = y;
    }
    return ESP_OK;
}
static void read_touch(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    static ws_touch_guard_t guard = {transfer, 0, 0, 0};
    data->state = LV_INDEV_STATE_RELEASED;
    unsigned attempts = guard.attempts;
    // loop() holds lvgl_gate, excluding manual touch configuration throughout recovery.
    if (ws_touch_guard_read(&guard, read_touch_points, data) != ESP_OK)
        data->state = LV_INDEV_STATE_RELEASED;
    if (guard.attempts != attempts) {
        ws_touch_map_invalidate();
        data->state = LV_INDEV_STATE_RELEASED;
    }
}
static uint32_t ticks() { return millis(); }
void setup()
{
    Serial.begin(115200);
    lvgl_gate = xSemaphoreCreateMutex();
    assert(lvgl_gate);
    i2c_config_t i2c = {};
    i2c.mode = I2C_MODE_MASTER;
    i2c.sda_io_num = WS_I2C_SDA;
    i2c.scl_io_num = WS_I2C_SCL;
    i2c.sda_pullup_en = GPIO_PULLUP_ENABLE;
    i2c.scl_pullup_en = GPIO_PULLUP_ENABLE;
    i2c.master.clk_speed = 400000;
    ESP_ERROR_CHECK(i2c_param_config(I2C_NUM_0, &i2c));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0));
    ESP_ERROR_CHECK(ws_product_reset(transfer));
    assert(board.init()); // Construct devices before configuring framebuffer allocation.
    assert(board.getLCD()->configFrameBufferNumber(1));
    assert(board.begin());
    // Dump and convert an 800x480 profile before LVGL polling and tests start.
    ws_touch_config_io_t startup_io = {nullptr, touch_read, touch_write, touch_delay};
    esp_err_t startup_ret = ws_touch_startup(&startup_io, touch_print, nullptr);
    if (startup_ret != ESP_OK) Serial.printf("GT911 startup configuration: %s\n", esp_err_to_name(startup_ret));
    ESP_ERROR_CHECK(ws_expander_set_pin(WS_EX_BACKLIGHT, true));

#if !WS_RS485_ECHO_ONLY
    // SD/Ethernet SPI initialization retained for comprehensive mode.
    spi_bus_config_t spi = {};
    spi.mosi_io_num = WS_SPI_MOSI; spi.miso_io_num = WS_SPI_MISO; spi.sclk_io_num = WS_SPI_SCLK;
    spi.quadwp_io_num = -1; spi.quadhd_io_num = -1; spi.max_transfer_sz = 4096;
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &spi, SPI_DMA_CH_AUTO));
#endif
    uart_config_t uart = {};
    uart.baud_rate = WS_UART_BAUD; uart.data_bits = UART_DATA_8_BITS;
    uart.parity = UART_PARITY_DISABLE; uart.stop_bits = UART_STOP_BITS_1;
    uart.flow_ctrl = UART_HW_FLOWCTRL_DISABLE; uart.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &uart));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, WS_UART_TX, WS_UART_RX, -1, -1));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 1024, 0, nullptr, 0));
    ESP_ERROR_CHECK(ws_tests_start(SPI2_HOST, UART_NUM_1, transfer, ws_expander_set_pin));

    lv_init();
    lv_tick_set_cb(ticks);
    lv_display_t *display = lv_display_create(WS_WIDTH, WS_HEIGHT);
    assert(display);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    const size_t bytes = WS_WIDTH * 40 * sizeof(uint16_t);
    void *buffer = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    assert(buffer);
    lv_display_set_buffers(display, buffer, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *touch = lv_indev_create();
    assert(touch);
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(touch, display);
    lv_indev_set_read_cb(touch, read_touch);
    ws_ui_create(true);
    ws_tests_set_touch_operation(touch_operation);
#if !WS_RS485_ECHO_ONLY
    /* Launch the automatic suite unless the RS485-only diagnostic is selected. */
    ws_tests_auto_request();
#endif
}
void loop()
{
    // This is the only LVGL thread. The diagnostics worker never calls LVGL.
    xSemaphoreTake(lvgl_gate, portMAX_DELAY);
    uint32_t wait = lv_timer_handler();
    xSemaphoreGive(lvgl_gate);
    delay(wait < 5 ? 5 : (wait > 20 ? 20 : wait));
}
