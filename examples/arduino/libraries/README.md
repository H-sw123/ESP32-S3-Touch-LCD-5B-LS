# Arduino libraries

[English](README.md) | [简体中文](README_ZH.md)

The first-party [board_config](board_config/) library exposes this product's configuration and compiles the canonical diagnostics from `examples/common` and the shared IDF board component. Keep the complete repository checkout; the sketch itself may be copied to a temporary build directory, as the shared CI does. No Board Manager or LVGL Adapter managed component is used by Arduino.

## Fixed upstream versions

The following libraries were taken from the corresponding Arduino Library Manager release archives. Retained files are byte-for-byte copies; no third-party source or configuration template was edited. Only build inputs, library metadata and all license/notice files remain. No upstream examples, demos or complete offline SDK were imported.

| Library | Version | Files before → retained | Bytes before → retained | License files |
| --- | --- | ---: | ---: | ---: |
| [ESP32_Display_Panel](ESP32_Display_Panel/) | 1.0.4 | 701 → 299 | 12,658,849 → 2,368,254 | 1 |
| [lvgl](lvgl/) | 9.6.0 | 6538 → 1464 | 194,507,552 → 25,851,427 | 34 |
| [ESP32_IO_Expander](ESP32_IO_Expander/) | 1.1.1 | 42 → 27 | 134,721 → 106,184 | 1 |
| [esp-lib-utils](esp-lib-utils/) | 0.2.3 | 56 → 31 | 140,490 → 84,787 | 1 |

LVGL 9.6 also requires its `include/` public headers: `src/lvgl_public.h` directly includes `../include/lvgl/lvgl.h`. Keep this tree in addition to `src/` and root headers. Retain embedded font/library licenses, including `scripts/built_in_font/font_license/`; a generic src-only slimming pass would break this release or omit required notices.

## Provenance and licensing

Upstream projects: [ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel), [LVGL](https://github.com/lvgl/lvgl), [ESP32_IO_Expander](https://github.com/esp-arduino-libs/ESP32_IO_Expander), [esp-lib-utils](https://github.com/esp-arduino-libs/esp-lib-utils). The Espressif libraries use Apache-2.0; LVGL uses MIT with additional embedded third-party notices. The repository's Apache-2.0 license does not replace upstream licenses.

SHA-256 of the source release archives (archives themselves are not included):

- ESP32_Display_Panel 1.0.4: `39eec79d5b518bd1e223f5f1ae341c0cb0f5b7af5db111888507b3317fc01a59`
- lvgl 9.6.0: `6f79292304c4d99b3ce64779c01e1d05bca6a3da371eedafa8d2c95e1a318956`
- ESP32_IO_Expander 1.1.1: `e0e9ae44eb5686ef49d2e19fd996aa2e32b85c2e1385110c74e91be3f97b1127`
- esp-lib-utils 0.2.3: `088926c5a202d972cc9affe1e364d3da909ef906af0f3dfde8f882fcf993a3e6`
