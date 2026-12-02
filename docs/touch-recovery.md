# GT911 startup and runtime recovery

[English](touch-recovery.md) | [简体中文](touch-recovery_ZH.md)

## Touch unavailable at startup

`No LCD touch found on I2C bus`, followed by `ID NOT READ` and `ESP_ERR_INVALID_STATE`, means Board Manager did not acquire a touch handle. No Adapter input exists, so normal runtime polling recovery cannot trigger. Responsive RTC and CH422G devices do not establish a healthy GT911.

After the first initialization failure, IDF verifies the product ID at `0x5d`. If needed, it logs expander state, bus levels and the alternate `0x14` response, performs one touch-only reset/address selection and verifies GT911 at `0x5d` again. Board Manager then retries handle creation. Continued failure is reported while other diagnostics remain visible; there is no infinite startup retry or false pass. An already healthy response avoids reset.

The complete CH422G output-state protection preserves backlight, LCD, SD and Ethernet intentions. This path does not write touch configuration and cannot rule out supply, cable or interference faults.

## Earlier runtime evidence

An earlier field trace showed continuous read failures from about 302.740 through 786.742 seconds, at the roughly 33 ms polling interval, not repeated reboots. CH422G reads of `0x1d` differed from cached `0x1e`, with managed EXIO1 (touch reset) low. At about 303.597 seconds a read returned `0x00`; complete-output restoration returned `0x1e`, but touch stayed unavailable.

Raising EXIO1 alone does not repeat INT address selection. GT911 may remain unavailable or select `0x14`, but the trace did not prove an address change or distinguish reset/supply, interference and I2C readback faults. It predates the current recovery implementation and is not evidence that the new code has reproduced or eliminated the field problem.

## Recovery sequence

Both frameworks share `waveshare_touch_recovery.c` and the CH422G state owner:

1. Three consecutive touch-read failures trigger one diagnostic/recovery on the following poll. Isolated failures do not reset the controller.
2. Log SDA/SCL, cached/physical CH422G state and GT911 ID at `0x5d`; probe `0x14` when the primary is unavailable. Readback values are valid only when their operation returned `ESP_OK`.
3. Assert EXIO1 low while preserving the complete output state and restore output mode. Confirm reset low before driving INT low to avoid fighting a working interrupt output. Hold address selection, release reset, wait for startup and restore INT as input. The expander mutex covers the whole sequence, preserving other outputs.
4. Require GT911 ID at `0x5d` and an actual read through the existing driver before normal polling resumes. ACK or ID alone is insufficient.
5. On failure, report released touch and wait **five seconds** before retrying. Do not continue accessing the missing device every 33 ms or hide failures by changing driver log levels.

IDF uses Adapter `custom_touch_read` with the existing Board Manager handle. Arduino continues official Display Panel `readPoints()`. Recovery runs under the existing LVGL lock, excluding configuration writes; the UI may pause for hundreds of milliseconds while the test worker remains independent.

Runtime recovery does not reinitialize the whole board, allocate another touch handle or write the GT911 range/executable firmware. [Startup range conversion](touch-config.md) is separate. A failed bus may also prevent reset recovery.

IDF auxiliary I2C accesses reuse per-address handles for the board lifetime, avoiding repeated create/delete cleanup conflicts. Arduino already uses a fixed bus. This improvement alone does not establish resource leakage as the field root cause.

## Hardware retest

After rebuilding/flashing, run the complete mode for at least 30 minutes with repeated touches and full retests; use RS485 echo mode for isolation when needed. Capture the first error and surrounding logs, especially:

```text
ws_touch: Recovery #1: SDA=... SCL=..., CH422G=... expected=... actual=...
ws_touch: GT911 address 0x5d: ...
ws_touch: GT911 alternate 0x14: ...
ws_touch: GT911 recovered at 0x5d; normal polling resumed
```

Repeated recovery failures require measurements of GT911/CH422G supply, EXIO1/reset and SDA/SCL at the fault. Only a correct ID at `0x14` establishes an address change; abnormal expander readback still needs electrical verification. Frequent recurrence after successful recovery is not a stability pass. Historical software results are in the [validation record](validation.md); this repository cleanup performs no flashing or long-duration hardware test.
