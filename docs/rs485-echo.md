# RS485 byte-for-byte echo

[English](rs485-echo.md) | [简体中文](rs485-echo_ZH.md)

The default is the [complete automatic test](automatic-test.md). For isolated RS485 testing, change `WS_RS485_ECHO_ONLY` in `examples/common/test_mode.h` from `0` to `1` and rebuild; set it back to `0` to restore the complete suite.

## Operation

1. Connect RS485 A/B to the matching adapter terminals and the required signal ground. This mode does not need a CAN converter.
2. Configure both ends for **115200 8N1, no flow control**. The default comes from the shared board YAML.
3. Disable local echo in the computer terminal. Send data and wait for the reply. The board returns only received raw bytes, preserving `00`, `FF` and CR/LF without added headers, messages or newlines.
4. Touch selects **9600, 19200, 38400, 57600, 115200 or 921600**. Stop peer transmission first; wait until `Active` shows the new value, then change the peer. Restart restores 115200.
5. The display shows received bytes, completed transmitted bytes, software errors, and the first 32 bytes of the latest receive chunk as HEX/ASCII. Nonprintable ASCII becomes `.` only in the preview. Compare actual sent/received bytes on the computer to verify echo.

A useful HEX payload is `00 01 7F 80 FF 0D 0A 41 42 43`, which should return the same ten bytes. Disable automatic CR/LF insertion in the terminal.

## Half-duplex behavior

The board waits for about **20 ms of receive idle time** before transmitting, avoiding collision with an active sender. Each uninterrupted burst is limited to **4096 bytes**. Wait for the complete echo before sending again. The idle interval separates directions; it is not appended to the payload.

Oversize bursts are discarded with an error, not echoed while still arriving. UART read/write/completion failures are reported. Split reads and short writes preserve byte order. Uncertain transmissions are not retried automatically, avoiding duplicates. Allow adequate time for long replies at low baud rates.

The same UART worker handles baud changes after the current receive/echo operation, then clears old-rate input. Continuous traffic delays a change until idle. Changing baud does not send a test message.

## Isolation and limits

LCD, touch, CH422G initialization and backlight remain active. Automatic tests, RTC initialization, SD, Ethernet, Wi-Fi, CAN and periodic expander diagnostics are paused. Board Manager may create an idle SPI handle without performing SD/Ethernet transactions.

Repeated touch read failures still trigger [local reset/address recovery](touch-recovery.md), preserving other outputs and backing off for five seconds after a failure. Healthy touch adds no periodic scanning or expander writes.

TX counts confirm driver completion, not correct peer reception; software error counts are not a physical bit-error measurement. The earlier 115200 corruption needs byte/waveform comparison if it recurs. The `ws_echo` log reports mode, rate changes and errors without adding text to the RS485 payload. See [validation history](validation.md) for software checks.
