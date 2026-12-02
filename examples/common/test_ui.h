#pragma once
#include <stdbool.h>
#include "lvgl.h"
#if LVGL_VERSION_MAJOR != 9
#error "This product requires LVGL major version 9"
#endif
#ifdef __cplusplus
extern "C" {
#endif
void ws_ui_create(bool touch_ready);
#ifdef __cplusplus
}
#endif
