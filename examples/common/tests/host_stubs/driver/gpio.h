#pragma once
#include "esp_err.h"
enum { GPIO_MODE_INPUT = 1, GPIO_MODE_OUTPUT = 2 };
esp_err_t gpio_set_level(int pin, int level);
esp_err_t gpio_set_direction(int pin, int mode);
int gpio_get_level(int pin);
