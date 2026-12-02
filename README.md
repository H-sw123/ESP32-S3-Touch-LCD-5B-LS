<div align="center">
  <h1>ESP32-S3-Touch-LCD-5-LS</h1>
  <p><strong>Custom ESP32-S3 5-inch 1024×600 touch development board with W5500 Ethernet</strong></p>
  <p><strong>English</strong> | <a href="README_ZH.md">简体中文</a></p>
  <p><a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-Apache_2.0-blue.svg"></a></p>
  <p>
    <a href="https://www.waveshare.net/shop/ESP32-S3-Touch-LCD-5.htm">🛒 Base Product</a> &middot;
    <a href="#quick-start">📦 Firmware</a> &middot;
    <a href="examples/esp-idf/">🧩 ESP-IDF</a> &middot;
    <a href="examples/arduino/examples/">🔧 Arduino</a> &middot;
    <a href="examples/esp-idf/01_board_test/README.md">📖 Documentation</a>
  </p>
</div>

---

## ✨ Overview

This repository provides ESP-IDF and Arduino board tests for the LS customization of ESP32-S3-Touch-LCD-5, with W5500 Ethernet and a 1024×600 display. The linked shop page describes the base model; use this repository's schematic and board definitions for the custom hardware.

| Feature | Device / interface |
| --- | --- |
| MCU | ESP32-S3-WROOM-1-N16R8 |
| Memory | 16 MB Flash, 8 MB OPI PSRAM |
| Display | 5-inch, 1024×600, RGB565 parallel RGB |
| Touch | GT911, I2C |
| Ethernet / storage | W5500 / microSD, shared SPI |
| Industrial interfaces | SP3485 RS485, TJA1051T/3 CAN |
| RTC / IO expander | PCF85063 / CH422G |
| ESP-IDF board support | esp_board_manager + shared product component waveshare_esp_boards |
| Arduino display | ESP32_Display_Panel + LVGL 9 |

<a id="quick-start"></a>

## 📦 Quick Start

Source examples are available; no factory firmware download is registered in this repository.

1. Prepare the board, a USB data cable, a FAT32 microSD card, and Ethernet connected to a DHCP router.
2. For the bridge test, connect an RS232/485/422 TO CAN converter in transparent mode: RS485 115200 8N1, CAN 250 kbit/s, standard ID `0x678`.
3. Choose an ESP-IDF or Arduino example below and follow its setup and flashing instructions.
4. Read the automatic test results on the display; use `Tools / Details` for details, clock setting, throughput tests, and retries.

## 🧪 Examples

### ESP-IDF

| Example | Main feature |
| --- | --- |
| [01_board_test](examples/esp-idf/01_board_test/) | Automatic system, I2C, RTC, SD, Ethernet, RS485/CAN and Wi-Fi tests with touch interaction |

### Arduino

| Example | Main feature |
| --- | --- |
| [01_board_test](examples/arduino/examples/01_board_test/) | Shared test UI with Arduino display and touch initialization |

Startup prints the GT911 configuration, automatically converts a valid 800×480 profile to 1024×600, and verifies the complete readback; a matching profile is left unchanged. An invalid RTC receives a factory test time; set the actual time using the screen.

## 🛠️ Development Environment

| Framework | Version | Examples |
| --- | --- | ---: |
| ESP-IDF | v5.5.5, v6.1 | 1 |
| Arduino-ESP32 | 3.3.12 | 1 |

See [product configuration](.github/product.json) for framework versions and the complete Arduino FQBN.

## 📚 Resources

- [Custom board V1.2 schematic](hardware/schematic/ESP32-S3-Touch-LCD-5-LS-Schematic-V1.2.pdf)
- [Base model product page](https://www.waveshare.net/shop/ESP32-S3-Touch-LCD-5.htm)
- [Base model documentation (Chinese)](https://docs.waveshare.net/ESP32-S3-Touch-LCD-5/)
- [ESP-IDF instructions](examples/esp-idf/01_board_test/)
- [Arduino instructions](examples/arduino/examples/01_board_test/)

## 🤝 Support

For product usage, hardware, or order questions, contact [Waveshare support](https://service.waveshare.com/) and specify the LS customization, display resolution, example, and framework version.

## 📄 License

First-party code is licensed under the [Apache License 2.0](LICENSE), Copyright 2026 Waveshare. Bundled third-party files retain their own licenses and copyright notices; see the [library inventory](examples/arduino/libraries/README.md).
