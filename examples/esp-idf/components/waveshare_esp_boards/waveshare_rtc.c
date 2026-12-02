#include "waveshare_rtc.h"
#include "waveshare_glue.h"
#include <string.h>

static int month_days(int year, int month)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[month - 1] + (month == 2 && year % 4 == 0);
}
bool ws_rtc_valid(const ws_rtc_time_t *t)
{
    return t && t->year >= 2000 && t->year <= 2099 && t->month >= 1 && t->month <= 12 &&
        t->day >= 1 && t->day <= month_days(t->year, t->month) &&
        t->hour >= 0 && t->hour < 24 && t->minute >= 0 && t->minute < 60 &&
        t->second >= 0 && t->second < 60;
}
bool ws_rtc_parse(const char *digits, ws_rtc_time_t *t)
{
    if (!digits || !t || strlen(digits) != 14) return false;
    int values[7];
    for (int n = 0; n < 14; ++n) if (digits[n] < '0' || digits[n] > '9') return false;
    for (int n = 0; n < 7; ++n) values[n] = (digits[2 * n] - '0') * 10 + digits[2 * n + 1] - '0';
    ws_rtc_time_t parsed = {values[0] * 100 + values[1], values[2], values[3], values[4], values[5], values[6]};
    if (!ws_rtc_valid(&parsed)) return false;
    *t = parsed;
    return true;
}
uint32_t ws_rtc_seconds(const ws_rtc_time_t *t)
{
    uint32_t days = 0;
    for (int y = 2000; y < t->year; ++y) days += y % 4 == 0 ? 366 : 365;
    for (int m = 1; m < t->month; ++m) days += month_days(t->year, m);
    days += t->day - 1;
    return ((days * 24 + t->hour) * 60 + t->minute) * 60 + t->second;
}
static int decode(uint8_t value)
{
    return (value & 15) > 9 || (value >> 4) > 9 ? -1 : (value >> 4) * 10 + (value & 15);
}
static uint8_t encode(int value) { return (value / 10) * 16 + value % 10; }
esp_err_t ws_rtc_read(ws_i2c_transfer_t transfer, ws_rtc_snapshot_t *out)
{
    if (!transfer || !out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    uint8_t start = 0;
    esp_err_t ret = transfer(WS_RTC_ADDRESS, &start, 1, out->raw, sizeof(out->raw));
    if (ret != ESP_OK) return ret;
    const uint8_t *r = out->raw;
    out->oscillator_stopped = (r[4] & 0x80) != 0;
    out->clock_stopped = (r[0] & 0x20) != 0;
    out->external_test = (r[0] & 0x80) != 0;
    int hour = decode(r[6] & ((r[0] & 2) ? 0x1f : 0x3f));
    if (r[0] & 2) hour = hour < 1 || hour > 12 ? -1 : hour % 12 + ((r[6] & 0x20) ? 12 : 0);
    int year = decode(r[10]);
    out->time = (ws_rtc_time_t){year < 0 ? -1 : 2000 + year, decode(r[9] & 0x1f),
        decode(r[7] & 0x3f), hour, decode(r[5] & 0x7f), decode(r[4] & 0x7f)};
    out->valid_calendar = ws_rtc_valid(&out->time) && (r[8] & 7) <= 6;
    return ESP_OK;
}
esp_err_t ws_rtc_set(ws_i2c_transfer_t transfer, const ws_rtc_time_t *time)
{
    if (!transfer || !ws_rtc_valid(time)) return ESP_ERR_INVALID_ARG;
    uint8_t reg = 0, control;
    esp_err_t ret = transfer(WS_RTC_ADDRESS, &reg, 1, &control, 1);
    if (ret != ESP_OK) return ret;
    /* Normal oscillator, 24-hour mode; retain correction and crystal load. */
    uint8_t run[] = {0, control & 0x05}, stop[] = {0, (control & 0x05) | 0x20};
    ret = transfer(WS_RTC_ADDRESS, stop, sizeof(stop), NULL, 0);
    if (ret == ESP_OK) {
        uint8_t date[] = {4, encode(time->second), encode(time->minute), encode(time->hour),
            encode(time->day), (uint8_t)((ws_rtc_seconds(time) / 86400 + 6) % 7),
            encode(time->month), encode(time->year - 2000)};
        ret = transfer(WS_RTC_ADDRESS, date, sizeof(date), NULL, 0);
    }
    esp_err_t restart = transfer(WS_RTC_ADDRESS, run, sizeof(run), NULL, 0);
    return ret != ESP_OK ? ret : restart;
}
esp_err_t ws_rtc_initialize(ws_i2c_transfer_t transfer, bool *initialized)
{
    if (!initialized) return ESP_ERR_INVALID_ARG;
    *initialized = false;
    ws_rtc_snapshot_t current;
    esp_err_t ret = ws_rtc_read(transfer, &current);
    if (ret != ESP_OK) return ret;
    if (current.valid_calendar && !current.oscillator_stopped && !current.clock_stopped && !current.external_test)
        return ESP_OK;
    const ws_rtc_time_t factory = WS_RTC_FACTORY_TIME;
    ret = ws_rtc_set(transfer, &factory);
    if (ret == ESP_OK) *initialized = true;
    return ret;
}
