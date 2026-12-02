# 01_board_test · ESP-IDF

[English](README.md) | [简体中文](README_ZH.md)

## What It Does

Runs eight automatic board tests with a 1024×600 LVGL 9 UI through Board Manager and the LVGL Adapter. Startup prints the GT911 configuration and converts a valid 800×480 profile to 1024×600 with full readback verification.

## Hardware Required

Use the ESP32-S3-Touch-LCD-5-LS, a FAT32 microSD card, a DHCP Ethernet connection, and nearby Wi-Fi access points. For both bridge directions, connect a transparent RS485-to-CAN converter configured for RS485 115200 8N1, CAN 250 kbit/s, standard ID `0x678`, with appropriate CAN termination.

## How to Run

Activate a supported ESP-IDF version from the [product configuration](../../../.github/product.json), then run the following in this example directory; the product component generates its shared board configuration during CMake configuration.

```bash
python -m pip install --upgrade esp-bmgr-assist
idf.py bmgr -b esp32_s3_touch_lcd_5_ls
idf.py build
idf.py flash monitor
```

## Expected Result

The display shows automatic PASS/FAIL results and a cursor following touch; `Tools / Details` opens individual tests, RTC setting, touch-update retry, and Ethernet throughput controls. Wi-Fi checks scanning only, Ethernet checks link/DHCP, and the RTC test checks ticking rather than absolute accuracy.

## Troubleshooting

Missing SD, Ethernet link, or converter ACK causes the relevant test to fail; SD and Ethernet access are serialized because they share SPI. Use a separate build directory when switching SDKs, flash the bootloader together with the application after Flash timing changes, and note that existing `sdkconfig` overrides the 120 MHz/ECC defaults.
