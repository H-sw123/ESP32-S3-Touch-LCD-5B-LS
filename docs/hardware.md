# Hardware evidence and board definition

[English](hardware.md) | [简体中文](hardware_ZH.md)

The primary reference is the [custom V1.2 schematic](../hardware/schematic/ESP32-S3-Touch-LCD-5-LS-Schematic-V1.2.pdf). Its contents are unchanged by relocation. The LS board differs from the base model, particularly by adding W5500 and ETH_RST.

Additional references are the [base product page](https://www.waveshare.net/shop/ESP32-S3-Touch-LCD-5.htm), [base model documentation](https://docs.waveshare.net/ESP32-S3-Touch-LCD-5/), [original demo](https://files.waveshare.net/wiki/ESP32-S3-Touch-LCD-5/ESP32-S3-Touch-LCD-5-Demo.zip) and [ESP32_Display_Panel 1.0.4](https://github.com/esp-arduino-libs/ESP32_Display_Panel/tree/v1.0.4). The demo is external evidence; its libraries and examples are not copied into this repository.

## Wiring

| Function | Device / signal | ESP32 GPIO / expander |
| --- | --- | --- |
| MCU | ESP32-S3-WROOM-1-N16R8 | 16 MB Flash, 8 MB OPI PSRAM |
| I2C | SDA / SCL | 8 / 9 |
| RGB control | HSYNC / VSYNC / DE / PCLK | 46 / 3 / 5 / 7 |
| RGB blue | B3…B7 | 14, 38, 18, 17, 10 |
| RGB green | G2…G7 | 39, 0, 45, 48, 47, 21 |
| RGB red | R3…R7 | 1, 2, 42, 41, 40 |
| Touch | GT911, INT | 4; hold low during reset for 0x5d, then restore input; runtime polling |
| RTC | PCF85063, 7-bit 0x51 | Shared I2C |
| IO expander | CH422G | 7-bit config 0x24, output 0x38, physical IO readback 0x26 |
| Expanded outputs | Touch reset / backlight / LCD reset | EXIO1 / EXIO2 / EXIO3 |
| SPI | MOSI / SCLK / MISO | 11 / 12 / 13; shared by SD and W5500 |
| SD | CS | EXIO4, active low |
| Ethernet | W5500 CS / RESET | GPIO6 / EXIO6 |
| Ethernet interrupt | ETH_INT | RXD2 connector net, not connected to ESP32; driver polls |
| RS485 | SP3485, automatic direction | TX44 / RX43; no extra RTS |
| CAN | TJA1051T/3 | TX15 / RX16; check both termination ends |
| USB | D- / D+ | 19 / 20; USB Serial/JTAG console |

RS485 uses ordinary UART mode. U5, Q1, R26, C13 and D7 control DE/RE automatically; there is no independent GPIO/RTS to enable transmission ahead of TXD. The default is 115200 8N1 with a 9600 comparison setting. The worker serializes rate changes and clears old-rate input. See [RS485 diagnostics](rs485.md) for the earlier prefix corruption and its limits. The fitted Q1 was reported as **BSS138LT1G, marked J1**; this identification comes from the physical part, not a model label in the schematic.

Power, charging and optional PoE are hardware circuits. The schematic does not establish a readable battery-voltage ADC or charging-state input, so no such software test is invented. Unverified expander pins are not exposed for arbitrary toggling.

## Display configuration

The current product YAML/generated constants specify **1024×600, RGB565, 16 data lines, 28 MHz PCLK, falling edge**, horizontal pulse/back/front porch **20/140/80**, vertical **5/18/20**, no rotation or mirroring. Touch targets 1024×600. Both frameworks derive hardware constants from the same YAML; do not substitute base 5B presets or early demo timings.

ESP-IDF uses three PSRAM RGB565 framebuffers totaling **3,686,400 bytes**, a **1024×10-pixel** bounce buffer and Adapter `TRIPLE_PARTIAL`, with framebuffer-count checks at startup. Arduino uses one RGB framebuffer and one **1024×40 RGB565** LVGL drawing buffer (**81,920 bytes**). RGB flush copies synchronously; only `loop()` runs the LVGL timer, with `millis()` supplying ticks.

## Board Manager and product glue

The single shared IDF component is `examples/esp-idf/components/waveshare_esp_boards`. YAML defines `i2c_control`, `spi_storage_eth`, `uart_rs485`, `display_lcd` and `lcd_touch`. CMake invokes the managed Board Manager generator for the active IDF, with generated C confined to `build/board_config`. Examples discover the component through `EXTRA_COMPONENT_DIRS`.

Board Manager creates LCD/touch handles after product CH422G sequencing using delayed initialization. The product factory callback only chooses GT911. Adapter owns the LVGL task, locking, flush, draw buffers and input registration. The board component itself has no LVGL/Adapter dependency; the display application does.

Product glue remains for these hardware-specific requirements:

1. **CH422G protocol and sequencing.** `waveshare_expander.c` owns complete output state and one mutex for both frameworks. Masked changes preserve other pins; duplicate initialization and undefined-pin writes fail. Idle checks read physical IO roughly once per second, with delays during long tests. Mismatch recovery restores the complete intended state and verifies it; healthy outputs are not continuously rewritten. See [backlight diagnostics](backlight.md).
2. **SD selection through the expander.** Native SDSPI CS accepts an ESP32 GPIO. The product first stops/uninstalls Ethernet and its receive task, sends at least 74 SD startup idle clocks, then asserts EXIO4. After read-only access and unmount, it releases CS and clocks out MISO. Cleanup failure blocks Ethernet; a failed SD mount alone does not. This serial test is not a general concurrent SD/Ethernet service.
3. **W5500 setup.** External reset, interrupt polling, unique MAC derivation and DHCP/netif integration.
4. **RTC and industrial interfaces.** PCF85063 diagnostics, invalid-clock factory initialization, manual setting and ticking; automatic-direction RS485 tests; TWAI uses the new driver because Board Manager does not supply this node.
5. **GT911 configuration.** The shared transaction updates the device's existing profile for the required range, version, checksum and Fresh, mutually excluding polling. Board Manager still owns the driver/handle; no duplicate driver is embedded. See [touch configuration](touch-config.md).

Hardware constants remain in this component; `examples/common` contains shared tests/UI, not another board component. Arduino uses official ESP32_Display_Panel custom-board configuration and its own I2C/display initialization. It neither uses nor claims IDF managed Board Manager/Adapter. Its constants come from the same YAML.
