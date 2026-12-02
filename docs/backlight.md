# Backlight state and diagnostics

[English](backlight.md) | [简体中文](backlight_ZH.md)

A reported completely dark display coincided with CH422G EXIO2 becoming low. EXIO2 controls `LCD_DISP`, but this observation alone cannot distinguish an incorrect write, an expander reset or an electrical fault. The application has no automatic screen-off function; LVGL Adapter automatic sleep is disabled by default.

## Preserve the complete output state

CH422G output writes replace all eight bits. The shared `waveshare_expander.c` module is the sole owner of the output state for reset sequences, backlight, SD selection and Ethernet reset:

```c
next = (previous & ~mask) | (value & mask);
```

Reading the cached value, writing the complete byte and updating the cache after success occur under one mutex. ESP-IDF and Arduino compile the same implementation. Duplicate initialization is rejected. Startup outputs progress through `0x10` (SD deselected), `0x1a` (LCD/touch reset released) and `0x1e` (backlight enabled).

| Operation in sequence | Output | EXIO2 |
| --- | --- | --- |
| Release Ethernet reset | `0x5e` | 1 |
| Select SD | `0x4e` | 1 |
| Assert Ethernet reset | `0x0e` | 1 |
| Deselect SD | `0x1e` | 1 |

Earlier runtime writes already merged individual bits, but startup had a separate full-byte path and local state. These paths are now unified. Successful I2C writes are also distinguished from subsequent handle-cleanup failures so the cache does not lag a completed write. Neither change proves the original field failure's cause without a captured fault trace.

## Readback and logs

The shared test task reads physical IO levels at 7-bit address `0x26`, comparing only managed EXIO1/2/3/4/6, approximately once per second when not busy. Long tests delay this check. [RS485 echo mode](rs485-echo.md) pauses periodic diagnostics; repeated touch failures can still trigger [local recovery](touch-recovery.md). Healthy outputs are not continuously rewritten, and a failed read does not supply a value to write back.

A mismatch is logged before restoring the saved complete configuration/output and verifying the physical levels again:

```text
ws_ch422g: IO mismatch: expected=0x1e actual=0x1a; restoring outputs
ws_ch422g: Restored outputs=0x1e
```

This example differs only in the backlight bit. Recovery preserves the current SD and Ethernet intentions rather than writing a fixed byte. An ACK alone does not count as physical restoration; mismatched levels or bus errors produce `Output check/restore failed`.

All output changes log `Outputs old -> new (mask=...)`. Capture complete serial logs around a recurrence to distinguish an application write, physical/cache mismatch, I2C failure and reboot. Readback recovery is diagnostic protection, not proof that power or electrical problems are eliminated.
