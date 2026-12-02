# Inventory and naming

[English](inventory.md) | [简体中文](inventory_ZH.md)

## Current template-cleanup inventory

The repository contains **one first-party ESP-IDF project and one first-party Arduino sketch**, both named `01_board_test`. The IDF example remains at `examples/esp-idf/01_board_test`. Arduino is now at `examples/arduino/examples/01_board_test/01_board_test.ino`; `board_config` provides the shared sources and configuration through the normal library mechanism.

| Category | Maintained count / treatment |
| --- | --- |
| First-party IDF examples | 1 |
| First-party Arduino sketches | 1 |
| Bundled third-party library examples | 0; four fixed-version libraries contain no upstream sketches |
| Shared product IDF component | 1, `waveshare_esp_boards` |
| Original TOUCH reference | Preserved, not a build component or example |
| Factory binaries | 0 maintained binaries |
| Deprecated/duplicate examples | 0 maintained examples |

The schematic was relocated, without changing its contents, to `hardware/schematic/ESP32-S3-Touch-LCD-5-LS-Schematic-V1.2.pdf`. The Arduino sketch directory was relocated without changing its name; no duplicate entry remains.

The existing product discoverer finds all/name/path selectors and rejects invalid selectors, empty inventories and duplicate names. It excludes components, managed_components, libraries, third_party, vendor, backup, archive, deprecated, factory, firmware and build directories. Current build entries are two IDF versions plus one Arduino version; both examples use the display.

The shared template discovers two IDF version entries and one Arduino entry. The single Build workflow calls the shared template after product-specific tests and a strict selector guard. The guard retains explicit errors for unknown/empty selectors and duplicate names.

## Original creation record

Before the original implementation, the repository had an initialization README and the supplied schematic but no product source examples. The original mapping was therefore:

| Original | Created |
| --- | --- |
| No IDF example | `examples/esp-idf/01_board_test` |
| No Arduino sketch | `examples/arduino/examples/01_board_test/01_board_test.ino` |

The increase from zero to one per framework was intentional creation, not an incomplete rename. Names are unique within each framework; name selection specifies a framework. Naming follows `^[0-9]{2}_[a-z0-9]+(?:_[a-z0-9]+)*$`, restoring the underscores lost in the original Markdown expression.

Externally downloaded original demos were audit references, never first-party entries. The subsequently supplied three files under `examples/esp-idf/components/TOUCH/` also remain references. Only `waveshare_esp_boards` is loaded through `EXTRA_COMPONENT_DIRS`. Generated Board Manager files, sdkconfig and cached dependencies may appear in broad filesystem inventories but are excluded from maintained examples and Git delivery.
