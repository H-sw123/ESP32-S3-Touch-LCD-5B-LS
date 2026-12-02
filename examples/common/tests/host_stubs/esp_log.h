#pragma once
#include "esp_err.h"
static inline const char *esp_err_to_name(esp_err_t error) { return error ? "ESP_FAIL" : "ESP_OK"; }
static inline void host_log(const char *tag, const char *format, ...) { (void)tag; (void)format; }
#define ESP_LOGI(tag, ...) host_log(tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) host_log(tag, __VA_ARGS__)
#define ESP_LOGE(tag, ...) host_log(tag, __VA_ARGS__)
