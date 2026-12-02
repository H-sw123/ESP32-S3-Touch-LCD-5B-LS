# Automatic board test

[English](automatic-test.md) | [简体中文](automatic-test_ZH.md)

The default `WS_RS485_ECHO_ONLY=0` runs the complete automatic suite. The [RS485 echo mode](rs485-echo.md) remains available by setting the flag to `1` and rebuilding; touch recovery remains enabled.

ESP-IDF and Arduino share the test logic and UI. Startup runs one round of eight results, shown as WAIT, RUNNING, PASS or FAIL. Independent tests continue after a failure. `Retest all` starts a new round when idle; the header and `ws_auto` log show the round and elapsed time. Touch coordinates follow the contact and retain the last position after release.

## Preparation

1. With power disconnected, insert a FAT32 microSD card. Connect Ethernet to a DHCP router and provide a nearby 2.4 GHz Wi-Fi access point.
2. Connect both board interfaces to an RS232/485/422 TO CAN converter configured for RS485. Match CAN H/L, RS485 A/B and the required signal ground; power and terminate the converter according to its manual.
3. Use normal CAN mode at **250 kbit/s** with termination at both physical bus ends. Listen-only mode cannot acknowledge transmitted frames.
4. Use **115200 8N1** and bidirectional transparent conversion. CAN-to-RS485 must forward only the payload, without ID, DLC, headers, checksums or newlines. RS485-to-CAN must produce one standard data frame containing all eight bytes, with ID **0x678 (decimal 1656)**. Configure a suitable packetization interval and disable automatic transmit, echo and looping.

These are the application's protocol requirements, not a claim that every converter's factory settings are compatible. A protocol mismatch alone does not establish a hardware fault.

## Pass criteria and order

| Test | PASS requires | Not covered |
| --- | --- | --- |
| System | Allocate, write and read 256 bytes of PSRAM | Full-memory stress or Flash erase/write |
| I2C | RTC register read, GT911 product ID and CH422G output-state check | Blind scanning of every address |
| RTC | Valid calendar/status, advancing 1–4 seconds over about 2.1 seconds; initialization includes readback | Absolute accuracy or backup retention |
| SD | Mount FAT, read up to 64 root entries, unmount and release chip select | File writes, full capacity or bad blocks |
| Ethernet | Initialize W5500, establish link and obtain a nonzero DHCP address, then release the driver | Internet access, throughput threshold or long-term stability |
| RS485 and CAN | Both bridge directions match completely | Long-line immunity or a full baud-rate stress test |
| Wi-Fi | Scan successfully and find at least one access point | Association, authentication or Internet access |

System, I2C and SD run first. Once SD releases shared SPI, Ethernet starts while RTC, Wi-Fi and the bridge tests run. Ethernet has about 12 seconds from startup for link/DHCP. Missing or unreadable SD does not block Ethernet if chip-select release, idle clocks and cleanup succeed. Failed unmount or unresolved SPI/driver cleanup does block it. SD remains FAIL when no card is present; Ethernet can independently PASS. A mount timeout cannot distinguish an absent card from a communication fault.

Wi-Fi scans actively for 60–120 ms per channel, then stops the radio. No detected access points is a failure that may be environmental. Ethernet shuts down after the round; the retained IP/result describes that round, not a continuously active connection.

## CAN and RS485 validation

1. Clear old receive data and generate an eight-byte payload: `C` followed by seven hexadecimal characters from a per-round random token. Transmit standard CAN ID `0x678` and require a TX acknowledgement.
2. Receive and compare all bytes on RS485 within two seconds. Split UART reads are allowed; missing bytes, extra framing and trailing bytes are not.
3. After the first direction passes, send `R` followed by the same token over RS485. Require a standard CAN data frame with ID `0x678`, DLC 8 and matching data within two seconds.
4. Both directions must pass before either result is PASS. Extended, remote, stale and echoed first-direction frames cannot pass. Transmit storage remains valid until the driver completes; timeout does not leave a stack payload in use.

The `ws_bridge` log includes baud rate, expected ID in hexadecimal/decimal, transmitted bytes, UART receive chunks and CAN ID/type/DLC/data. Reverse failures retain the first mismatch on screen and log at most eight rejected frames. `1/2 PASS` proves the first direction for that round. Check `ID`, `FRAME TYPE`, `LENGTH`, `DATA` and `RX timeout` separately; decimal 678 is `0x2A6`, not `0x678`. Older generic mismatch messages cannot identify which field failed.

## I2C, RTC and touch

`GT911 read: ESP_OK` means transport succeeded; `ID MATCH` is also required. Valid ID bytes are `39 31 31 00` or `39 31 31 30`, read from register `0x8140` using address bytes `81 40`. `ID MISMATCH` includes the actual bytes; `ID NOT READ` means transport failed. `ws_i2c` prints the same diagnostics.

An invalid RTC receives the factory baseline `2026-01-01 00:00:00`; an existing valid time is preserved and a failed I2C read never triggers a blind write. Startup prints touch configuration and converts a valid 800×480 profile to 1024×600. Later automatic checks are read-only. Visual display and touch-edge checks are not part of the eight automatic PASS results.

## Tools and retesting

`Tools / Details` retains nine detail pages. Either bus test button runs both bridge directions. Match converter settings after a baud-rate change; a full retest restores 115200. `Auto summary` returns to the overview. Manual RTC setting, touch configuration retry and [TCP throughput testing](ethernet-speed.md) remain available. Throughput needs the companion computer script and is outside the automatic round.

See the [validation history](validation.md) for software checks. Serializing SD/Ethernet and closing the driver do not by themselves prove that previous hardware faults or long-term stability issues are resolved.
