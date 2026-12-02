<div align="center">
  <h1>ESP32-S3-Touch-LCD-5-LS</h1>
  <p><strong>ESP32-S3 5 英寸 1024×600 触摸屏定制开发板，带 W5500 以太网</strong></p>
  <p><a href="README.md">English</a> | <strong>简体中文</strong></p>
  <p><a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-Apache_2.0-blue.svg"></a></p>
  <p>
    <a href="https://www.waveshare.net/shop/ESP32-S3-Touch-LCD-5.htm">🛒 基础型号产品页</a> &middot;
    <a href="#quick-start">📦 固件</a> &middot;
    <a href="examples/esp-idf/">🧩 ESP-IDF</a> &middot;
    <a href="examples/arduino/examples/">🔧 Arduino</a> &middot;
    <a href="examples/esp-idf/01_board_test/README_ZH.md">📖 文档</a>
  </p>
</div>

---

## ✨ 概述

本仓库面向基于 ESP32-S3-Touch-LCD-5 定制的 LS 型号，增加 W5500 以太网并使用 1024×600 屏幕，提供 ESP-IDF 和 Arduino 综合测试示例。商品页介绍的是基础型号；定制板接线以本仓库原理图和板定义为准。

| 功能 | 器件或接口 |
| --- | --- |
| MCU | ESP32-S3-WROOM-1-N16R8 |
| 存储器 | 16 MB Flash，8 MB OPI PSRAM |
| 显示 | 5 英寸，1024×600，RGB565 并行 RGB |
| 触摸 | GT911，I2C |
| 以太网 / 存储 | W5500 / microSD，共用 SPI |
| 工业接口 | SP3485 RS485、TJA1051T/3 CAN |
| RTC / IO 扩展 | PCF85063 / CH422G |
| ESP-IDF 板级支持 | esp_board_manager + 产品公共组件 waveshare_esp_boards |
| Arduino 显示 | ESP32_Display_Panel + LVGL 9 |

<a id="quick-start"></a>

## 📦 快速开始

当前提供源码示例，尚未登记可下载的出厂固件。

1. 准备开发板、USB 数据线、FAT32 microSD 卡及连接 DHCP 路由器的网线。
2. 如需验证总线桥接，连接 RS232/485/422 TO CAN 转换器，设置透明传输、RS485 115200 8N1、CAN 250 kbit/s、标准 ID `0x678`。
3. 选择下方 ESP-IDF 或 Arduino 示例，按示例说明安装环境并烧录。
4. 观察屏幕自动测试结果；`Tools / Details` 提供详情、校时、测速和重试入口。

## 🧪 示例

### ESP-IDF

| 示例 | 主要功能 |
| --- | --- |
| [01_board_test](examples/esp-idf/01_board_test/README_ZH.md) | 系统、I2C、RTC、SD、以太网、RS485/CAN、Wi-Fi 自动测试与触摸交互 |

### Arduino

| 示例 | 主要功能 |
| --- | --- |
| [01_board_test](examples/arduino/examples/01_board_test/README_ZH.md) | 复用综合测试 UI，使用 Arduino 显示和触摸初始化 |

开机先打印 GT911 配置，检测到有效的 800×480 配置时自动更新为 1024×600 并完整读回；已是目标分辨率时跳过。RTC 无效时设置出厂测试时间，实际时间可在屏幕上校准。

## 🛠️ 开发环境

| 开发框架 | 版本 | 示例数 |
| --- | --- | ---: |
| ESP-IDF | v5.5.5、v6.1 | 1 |
| Arduino-ESP32 | 3.3.12 | 1 |

版本和完整 Arduino FQBN 见 [产品配置](.github/product.json)。

## 📚 资料

- [定制板 V1.2 原理图](hardware/schematic/ESP32-S3-Touch-LCD-5-LS-Schematic-V1.2.pdf)
- [基础型号产品页](https://www.waveshare.net/shop/ESP32-S3-Touch-LCD-5.htm)
- [基础型号中文文档](https://docs.waveshare.net/ESP32-S3-Touch-LCD-5/)
- [ESP-IDF 使用说明](examples/esp-idf/01_board_test/README_ZH.md)
- [Arduino 使用说明](examples/arduino/examples/01_board_test/README_ZH.md)

## 🤝 支持

产品使用、硬件或订单问题请通过 [微雪技术支持](https://docs.waveshare.net/ESP32-S3-Touch-LCD-5/Technical-Support/)联系，并注明 LS 定制型号、屏幕分辨率、示例和框架版本。

## 📄 许可证

第一方代码采用 [Apache License 2.0](LICENSE)，Copyright 2026 Waveshare。第三方文件保留各自许可证及版权声明，详见[依赖清单](examples/arduino/libraries/README_ZH.md)。
