# GT911 800×480 to 1024×600 configuration update

[English](touch-config.md) | [简体中文](touch-config_ZH.md)

The register protocol is based on `send_fw()` in the supplied reference `examples/esp-idf/components/TOUCH/TOUCH.c`. It updates GT911 configuration, not executable controller firmware. LCD resolution is independently configured for 1024×600; this procedure changes the reported touch range.

## Startup and manual retry

After touch initialization and before LVGL polling or automatic tests, both frameworks print the original configuration. A valid 800×480 profile is automatically converted to 1024×600; an existing 1024×600 profile is not written. Only version `0x5B`, width/height, checksum and Fresh change; other panel parameters remain intact. There is at most one startup write attempt. `Retest all` does not repeat it. Invalid reads, unknown profiles and failed updates are logged while the UI continues; manual retry remains available.

`GT911 startup: detected 800x480; writing 1024x600 configuration` starts conversion. `GT911 startup: 1024x600 verified; config=0x5B; full readback matched` confirms that transaction. `already 1024x600; no write needed` confirms skipping. Failures include the stage/error instead of claiming success.

1. Open `Tools / Details` → `Screen / Touch`. `Run test / Refresh` reads the actual firmware version, configuration version and range again.
2. If startup failed and 800×480 remains, press `Write 1024x600` with stable power. Normal touch reads pause for the transaction.
3. Success requires complete readback agreement and consumption of the update flag. Matching resolution skips the write.
4. Test edges and corners. Power-cycle and inspect the original snapshot before automatic conversion: it must already be 1024×600 and startup must skip writing to establish retention. A successful same-boot readback is not a retention test.

RTC initialization is independent. The executable firmware version, such as `0x1060`, does not change as a result of this configuration update.

## Coordinate mapping

A valid 800×480 profile with correct checksum and cleared Fresh can operate the complete 1024×600 UI, including the bottom Tools button. Software maps coordinates without writing the controller. The cursor shows mapped coordinates while the configuration page reports the actual controller range. After conversion, 1024×600 coordinates are one-to-one.

Uncertain writes or invalid profiles suppress unverified touch points. Later polling rereads the configuration with existing recovery/backoff. After a runtime touch reset, the current point is discarded and range is reread to avoid stale scaling. Only the product's 800×480 and 1024×600 profiles are recognized.

## Serial snapshot

IDF reads through the Board Manager touch IO handle with the `ws_touch_dump` tag; Arduino uses `Serial` at 115200.

- `BEGIN GT911 read-only snapshot` and `END GT911 snapshot` delimit output.
- Six bytes from `0x8140` contain the four-byte Product ID and two-byte firmware version.
- All 186 bytes at `0x8047–0x8100` are printed with register addresses, up to 16 per line. The last line begins at `0x80F7` and contains ten bytes.
- The summary reports actual configuration version, range, checksum and Fresh. A bad checksum retains the raw data with `BAD`; nonzero Fresh is reported, not automatically cleared by the snapshot.
- Communication failures never produce invented bytes. IDF explicitly skips when no touch handle exists. Snapshot reading does not write, wait for changes, save a backup file or export executable firmware.

## Transaction boundaries

Check GT911 Product ID, all 186 bytes, checksum and Fresh first. Change width at `0x8048–0x8049` to `00 04`, height at `0x804a–0x804b` to `58 02` and version at `0x8047` to `0x5B`. Preserve electrode mapping, scanning, direction and sensitivity. Recompute checksum at `0x80ff`, write Fresh=1 at `0x8100`, wait for Fresh=0 and compare all first 185 bytes, including checksum.

Wrong chip identity, checksum errors, read/write failures, rejected updates and unknown ranges fail explicitly. The reference's complete fixed profile is never forced onto the device. After an uncertain write, read state again; rollback on a faulty bus and a separate recovery firmware image are not provided.

Startup conversion finishes before Adapter polling. IDF manual updates hold the Adapter lock; Arduino uses the existing I2C bus and shared LVGL mutex. Both compile the shared `waveshare_touch_config.c` implementation. No second touch driver or offline LVGL copy is added. The original `TOUCH/` reference stays unchanged and is excluded from components, the example matrix and linking.
