#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "waveshare_expander.h"
#include "waveshare_rtc.h"
#include "waveshare_touch_config.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "test_mode.h"
#include "rs485_echo.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Tests run on one worker; UI only submits commands and copies state. */
typedef enum { WS_INFO, WS_I2C, WS_RTC, WS_SD, WS_ETH, WS_RS485, WS_CAN, WS_WIFI, WS_TOUCH, WS_TEST_COUNT } ws_test_id_t;
typedef enum { WS_PENDING, WS_RUNNING, WS_PASS, WS_FAIL } ws_test_status_t;
typedef struct {
    char line[WS_TEST_COUNT][192];
    ws_test_status_t status[WS_TEST_COUNT];
    bool busy, eth_speed_active, automatic;
    uint32_t rs485_baud, round, elapsed_ms;
    uint64_t echo_rx_bytes, echo_tx_bytes;
    uint32_t echo_errors;
    uint8_t echo_sample[WS_ECHO_SAMPLE];
    size_t echo_sample_length;
} ws_snapshot_t;
typedef esp_err_t (*ws_expander_pin_t)(unsigned pin, bool high);
/* IDF: call before LCD initialization; prepares Wi-Fi/NVS before starting the
 * worker. RS485-only mode skips networking. Arduino retains lazy Wi-Fi startup. */
esp_err_t ws_tests_start(spi_host_device_t spi, uart_port_t uart, ws_i2c_transfer_t i2c, ws_expander_pin_t ex_pin);
bool ws_test_request(ws_test_id_t id);
/* One round, queued only while idle. Does not program touch configuration. */
bool ws_tests_auto_request(void);
/* Queue a rate change without transmitting. Supported rates: WS_RS485_BAUD_RATES. */
bool ws_rs485_baud_request(uint32_t baud);
bool ws_rtc_set_request(const ws_rtc_time_t *time);
typedef esp_err_t (*ws_touch_operation_t)(bool apply, ws_touch_config_status_t *status);
void ws_tests_set_touch_operation(ws_touch_operation_t operation);
bool ws_touch_program_request(void);
bool ws_eth_speed_request(void);
void ws_eth_speed_cancel(void);
void ws_tests_snapshot(ws_snapshot_t *out);
/* Caller supplies initialized I2C and GPIO; preserves SD CS high and ETH reset low. */
esp_err_t ws_product_reset(ws_i2c_transfer_t transfer);
#ifdef __cplusplus
}
#endif
