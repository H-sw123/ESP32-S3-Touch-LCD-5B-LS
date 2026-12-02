#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    void *context;
    esp_err_t (*read)(void *context, uint16_t reg, uint8_t *data, size_t length);
    esp_err_t (*write)(void *context, uint16_t reg, const uint8_t *data, size_t length);
    void (*delay_ms)(uint32_t ms);
} ws_touch_config_io_t;
typedef struct {
    uint16_t before_width, before_height, width, height, firmware;
    uint8_t version;
    bool changed;
} ws_touch_config_status_t;
/* Caller excludes touch polling for the complete transaction. Only GT911 with
 * a valid existing profile is supported. No executable firmware is replaced. */
esp_err_t ws_touch_configure(const ws_touch_config_io_t *io, bool apply, ws_touch_config_status_t *status);
/* Read-only raw snapshot, including checksum/Fresh failures. Caller excludes
 * touch polling. print receives complete lines, without a trailing newline. */
typedef void (*ws_touch_print_t)(void *context, const char *line);
esp_err_t ws_touch_dump(const ws_touch_config_io_t *io, ws_touch_print_t print, void *print_context);
/* Before input polling starts: dump original bytes, check the profile, then
 * convert 800x480 once. Native 1024x600 is left unchanged. No write retries. */
esp_err_t ws_touch_startup(const ws_touch_config_io_t *io, ws_touch_print_t print, void *print_context);
/* Single product touch controller. All mapping/configuration calls share the
 * UI lock. Validated reads select 800x480 scaling or native display coordinates.
 * Invalidate after a controller reset; prepare retries a read-only probe when
 * unknown. Never dispatch coordinates until prepare succeeds. */
void ws_touch_map_invalidate(void);
esp_err_t ws_touch_map_prepare(const ws_touch_config_io_t *io);
esp_err_t ws_touch_map_point(uint16_t *x, uint16_t *y);
#ifdef __cplusplus
}
#endif
