# LS 板级配置

[English](README.md) | [简体中文](README_ZH.md)

这是采用 Apache-2.0 的第一方 Arduino 库，通过普通库头文件搜索路径向所有编译单元提供显示和 LVGL 配置。草图先包含 `waveshare_board_test.h`，再包含 Panel 和 LVGL；依赖版本见[清单](../README_ZH.md)。

C 文件和头文件只转接 `examples/common` 与 `examples/esp-idf/components/waveshare_esp_boards` 中的唯一实现，保留一套硬件定义及 CH422G 状态、RTC、触摸配置/恢复和测试逻辑。请保留完整仓库及库的相对位置，不要把此文件夹单独安装到全局 sketchbook。

模板 CI 只移动草图，库仍从原仓库编译。Board Manager YAML 和生成的 `waveshare_hw.h` 继续由 IDF 公共组件管理；修改 YAML 后用组件内 `tools/generate_board.py` 重新生成常量，不在转接头文件中复制 GPIO 定义。
