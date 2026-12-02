#pragma once
/* LS schematic: constants not represented by native Board Manager device types.
 * EXIO0/5 and OD0/1 are NOT generic user outputs on this populated variant. */
#define WS_CH422_CONFIG_ADDR 0x24
#define WS_CH422_OUTPUT_ADDR 0x38
#define WS_CH422_INPUT_ADDR 0x26
#define WS_CH422_OUTPUT_MODE 0x01
#define WS_EX_TOUCH_RESET 1
#define WS_EX_BACKLIGHT 2
#define WS_EX_LCD_RESET 3
#define WS_EX_SD_CS 4
#define WS_EX_ETH_RESET 6
#define WS_TOUCH_INT 4
#define WS_ETH_CS 6
#define WS_ETH_SPI_HZ 20000000
#define WS_RTC_ADDRESS 0x51
/* Manufacturing baseline, deliberately not presented as the current wall time. */
#define WS_RTC_FACTORY_TIME {2026, 1, 1, 0, 0, 0}
#define WS_CAN_TX 15
#define WS_CAN_RX 16
#define WS_CAN_BITRATE 250000
