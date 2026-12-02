# 01_board_test · Arduino

[English](README.md) | [简体中文](README_ZH.md)

## What It Does

Runs the shared board-test UI using ESP32_Display_Panel and LVGL 9, with startup conversion of a valid 800×480 GT911 profile to 1024×600. This Arduino sketch uses its own display and input initialization, not ESP-IDF managed Board Manager or LVGL Adapter.

## Hardware Required

Use the ESP32-S3-Touch-LCD-5-LS, FAT32 microSD, DHCP Ethernet, and nearby Wi-Fi access points. The transparent RS485/CAN converter must use 115200 8N1, 250 kbit/s, and standard ID `0x678`, with matching CAN termination.

## How to Run

Install the Arduino-ESP32 version and use the FQBN in [product configuration](../../../../.github/product.json): ESP32S3 Dev Module, 16 MB Flash, OPI PSRAM, Huge APP partition, hardware CDC/JTAG USB, and USB CDC enabled at boot. Run the following from the repository root; the bundled fixed-version libraries and `board_config` supply shared product configuration without extra compiler flags.

```bash
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli compile --fqbn 'esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=huge_app,USBMode=hwcdc,CDCOnBoot=cdc' --libraries examples/arduino/libraries --export-binaries --output-dir build/01_board_test-3.3.12 examples/arduino/examples/01_board_test
```

## Expected Result

The display shows automatic test results and touch coordinates; `Tools / Details` opens the individual tests and settings. The serial console prints the original GT911 profile and startup update result at 115200 baud.

## Troubleshooting

Keep the complete repository checkout and pass its bundled libraries directory; `board_config` references the canonical shared product sources. Avoid globally installed duplicate library versions. Missing peripherals produce test failures; the Wi-Fi result covers scanning only, and Ethernet PASS covers link/DHCP only.
