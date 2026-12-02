#pragma once
#include "waveshare_expander.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    ws_i2c_transfer_t transfer;
    unsigned failures;
    unsigned attempts;
    int64_t retry_at_us;
} ws_touch_guard_t;
/* Before a touch driver exists: verify the product ID and, if unavailable,
 * diagnose both addresses and perform at most one touch-only reset. */
esp_err_t ws_touch_prepare(ws_i2c_transfer_t transfer);
/* Called by the existing UI owner while its LVGL lock is held. No new task,
 * driver instance, LVGL port, or automatic touch configuration programming. */
esp_err_t ws_touch_guard_read(ws_touch_guard_t *guard,
                             esp_err_t (*read)(void *), void *context);
#ifdef __cplusplus
}
#endif
