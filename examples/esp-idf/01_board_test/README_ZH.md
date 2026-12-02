# 01_board_test · ESP-IDF

[English](README.md) | [简体中文](README_ZH.md)

## 功能

通过 Board Manager 和 LVGL Adapter 显示 1024×600 LVGL 9 界面，执行八项自动测试。启动打印 GT911 原始配置，检测到有效的 800×480 配置时自动转换为 1024×600 并完整读回校验。

## 硬件需求

准备 ESP32-S3-Touch-LCD-5-LS、FAT32 microSD 卡、连接 DHCP 路由器的网线和附近的 Wi-Fi 热点。双向总线测试需连接透明传输的 RS485 转 CAN 转换器，设置 RS485 115200 8N1、CAN 250 kbit/s、标准 ID `0x678`，并正确配置 CAN 终端电阻。

## 怎么运行

启用[产品配置](../../../.github/product.json)列出的 ESP-IDF 环境，在本示例目录运行以下命令；产品公共组件在 CMake 配置阶段生成共享板配置。

```bash
python -m pip install --upgrade esp-bmgr-assist
idf.py bmgr -b esp32_s3_touch_lcd_5_ls
idf.py build
idf.py flash monitor
```

## 预期现象

屏幕显示自动测试的 PASS/FAIL 结果及跟随触摸的光标，`Tools / Details` 可进入单项测试、RTC 校时、触摸更新重试和网口测速。Wi-Fi 仅验证扫描，ETH 验证链路/DHCP，RTC 验证走秒而非绝对时间精度。

## 常见问题

无 SD 卡、无网线链路或转换器未应答会使对应项失败；SD 和以太网共用 SPI，测试按顺序使用。更换 SDK 时使用独立构建目录，修改 Flash 时序后连同 bootloader 完整烧录；已有 `sdkconfig` 优先于 120 MHz/ECC 默认配置。
