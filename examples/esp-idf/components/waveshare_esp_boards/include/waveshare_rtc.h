#pragma once
#include "waveshare_expander.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int year, month, day, hour, minute, second; } ws_rtc_time_t;
typedef struct {
    ws_rtc_time_t time;
    uint8_t raw[11];
    bool oscillator_stopped, clock_stopped, external_test, valid_calendar;
} ws_rtc_snapshot_t;
/* Local wall time, 2000..2099. UI input is exactly YYYYMMDDhhmmss. */
bool ws_rtc_parse(const char *digits, ws_rtc_time_t *time);
bool ws_rtc_valid(const ws_rtc_time_t *time);
uint32_t ws_rtc_seconds(const ws_rtc_time_t *time);
esp_err_t ws_rtc_read(ws_i2c_transfer_t transfer, ws_rtc_snapshot_t *out);
/* Explicit user action only. Preserves CAP_SEL, correction, alarms and timer.
 * Even an uncertain write failure attempts to release STOP before returning. */
esp_err_t ws_rtc_set(ws_i2c_transfer_t transfer, const ws_rtc_time_t *time);
/* Startup only: retain a valid clock; initialize an invalid clock once.
 * Bus read failures never trigger a write. Caller verifies readback/ticking. */
esp_err_t ws_rtc_initialize(ws_i2c_transfer_t transfer, bool *initialized);
#ifdef __cplusplus
}
#endif
