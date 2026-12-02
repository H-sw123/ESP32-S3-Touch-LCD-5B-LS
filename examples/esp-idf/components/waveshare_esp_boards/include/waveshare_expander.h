#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef esp_err_t (*ws_i2c_transfer_t)(uint8_t addr, const uint8_t *tx, size_t tx_n, uint8_t *rx, size_t rx_n);
/* Initialize once before tasks start. Subsequent calls never reset live outputs. */
esp_err_t ws_expander_init(ws_i2c_transfer_t transfer);
/* One owner/lock for initialization, reset, backlight, SD CS and Ethernet reset. */
esp_err_t ws_expander_update(uint8_t mask, uint8_t value);
esp_err_t ws_expander_set_pin(unsigned pin, bool high);
/* Read physical IO levels; log and restore the saved complete state if needed. */
esp_err_t ws_expander_check(void);
/* Diagnostic read only; actual is valid only on ESP_OK. */
esp_err_t ws_expander_snapshot(uint8_t *expected, uint8_t *actual);
/* Product GT911 reset/address selection; preserves all other desired outputs.
 * Caller must exclude touch polling/configuration for the complete operation. */
esp_err_t ws_expander_touch_reset(void);
#ifdef __cplusplus
}
#endif
