# RTC setting and ticking test

[English](rtc.md) | [简体中文](rtc_ZH.md)

The PCF85063A seconds register's OS bit records that its oscillator stopped. It can also be set while the crystal stabilizes after power-up and does not clear automatically when oscillation resumes. An invalid-time message therefore does not alone prove a failed RTC or a currently stopped oscillator.

Refer to Control_1, Oscillator Stop and calendar registers in the [NXP datasheet](https://www.nxp.com/docs/en/data-sheet/PCF85063A.pdf). The product uses 7-bit address `0x51`.

## Automatic initialization

Startup reads the RTC. Only OS, STOP, external-test mode or an invalid calendar triggers the factory test baseline **2026-01-01 00:00:00**, followed by readback and an approximately two-second ticking check. Valid existing time is preserved; failed I2C reads never trigger a blind write. Initialization waits until device uptime exceeds 2.2 seconds before clearing OS to allow oscillator stabilization.

`WS_RTC_FACTORY_TIME` in the shared component's `include/waveshare_glue.h` defines this value for both frameworks, independently of build-host time zones. It is a manufacturing baseline, not actual current time or network synchronization. The current boot reports `Factory baseline; NOT current time` after initialization. Later boots retain valid stored time without claiming accuracy. Retention needs a separate power-cycle test.

## Manual setting

1. Open `RTC clock` → `Set RTC time`.
2. Enter 14 digits `YYYYMMDDhhmmss` from a trusted local clock, in 24-hour format. Years 2000–2099 are supported; invalid dates/leap days are rejected.
3. Press `Apply / Check ticking` at the corresponding time. The entry does not advance while waiting; update it before submitting. Touch/scheduling latency makes this unsuitable for precision synchronization.
4. The program clears OS, writes time, verifies readback, waits about two seconds and checks progression. Only completed checks produce `Set/readback verified; ticking OK`.

`Cancel` does not write. `Run test / Refresh` only reads and checks ticking; it does not reapply the startup baseline. Results are snapshots, not a continuously updating clock. Both frameworks share setting, diagnostics and UI code.

Setting temporarily asserts STOP, writes seconds through year including computed weekday, then restores oscillator operation and 24-hour mode. CAP_SEL, correction-interrupt settings, offset, RAM, alarms and timers are preserved; no whole-chip software reset is used. Write failures still attempt to clear STOP and report potentially incomplete time. A faulty bus may prevent that recovery.

## Diagnostics

`ws_rtc` logs Control_1, OS, STOP, EXT_TEST, calendar validity, raw `0x00–0x0a` registers and the result. Read-only checks support existing 12-hour mode. Years use a 2000 base; data written under another century convention needs correction.

- OS that cannot be cleared or soon returns requires checks of supply, 32.768 kHz crystal and surrounding circuitry.
- STOP=1 means counting is stopped and is reported separately from historical OS.
- I2C errors require investigation of the shared RTC/GT911/CH422G bus.
- A ticking pass establishes short-term counting only. Keep the backup battery connected, remove main power, restore it and compare against a trusted clock to check retention.

Reported OS and earlier I2C/touch/expander errors have not been shown to share one cause. Diagnostics and clock setting do not by themselves fix a shared-bus fault.
