# LS board configuration

[English](README.md) | [简体中文](README_ZH.md)

This first-party Apache-2.0 Arduino library keeps display/LVGL configuration visible to every library translation unit through the normal library include path. The sketch includes `waveshare_board_test.h` before Panel and LVGL headers; use the bundled library versions listed in [the inventory](../README.md).

Its thin C/header wrappers reference the canonical implementation in `examples/common` and `examples/esp-idf/components/waveshare_esp_boards`. This preserves one hardware definition and one implementation of CH422G state, RTC, touch configuration/recovery and tests. Keep the complete checkout and this library's repository location; do not install the library folder alone into a global sketchbook.

Only the sketch is relocated by CI; libraries compile from the original checkout. Board Manager YAML and generated `waveshare_hw.h` remain owned by the IDF shared component. Update the YAML and regenerate constants with that component's `tools/generate_board.py`; never duplicate GPIO values in the forwarding headers.
