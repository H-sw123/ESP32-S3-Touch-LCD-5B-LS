# 01_board_test · Arduino

[English](README.md) | [简体中文](README_ZH.md)

## 功能

使用 ESP32_Display_Panel 和 LVGL 9 运行共享综合测试 UI，启动时将有效的 800×480 GT911 配置自动转换为 1024×600。Arduino 使用独立的显示和输入初始化，不使用 ESP-IDF managed Board Manager 或 LVGL Adapter。

## 硬件需求

准备 ESP32-S3-Touch-LCD-5-LS、FAT32 microSD 卡、DHCP 以太网连接及附近的 Wi-Fi 热点。透明 RS485/CAN 转换器需设置 115200 8N1、250 kbit/s、标准 ID `0x678`，并配置匹配的 CAN 终端电阻。

## 怎么运行

安装[产品配置](../../../../.github/product.json)列出的 Arduino-ESP32 并使用其中的 FQBN：ESP32S3 Dev Module、16 MB Flash、OPI PSRAM、Huge APP 分区、hardware CDC/JTAG USB、启动时启用 USB CDC。在仓库根目录运行以下命令；随仓库提供的固定版本库和 `board_config` 向所有编译单元提供共享配置，无须额外编译参数。

```bash
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli compile --fqbn 'esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=huge_app,USBMode=hwcdc,CDCOnBoot=cdc' --libraries examples/arduino/libraries --export-binaries --output-dir build/01_board_test-3.3.12 examples/arduino/examples/01_board_test
```

## 预期现象

屏幕显示自动测试结果和触摸坐标，`Tools / Details` 提供单项测试及设置。串口以 115200 波特率打印 GT911 原始配置和开机更新结果。

## 常见问题

请保留完整仓库并指定随仓库提供的库目录，`board_config` 引用唯一的产品共享源码；避免全局安装的同名库版本干扰。缺少外设会导致对应项失败，Wi-Fi 只验证扫描，ETH 通过只代表链路/DHCP 验证成功。
