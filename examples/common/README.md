# Shared product diagnostics

[English](README.md) | [简体中文](README_ZH.md)

ESP-IDF and Arduino compile the same diagnostic engines and UI from this directory. Hardware definitions and product glue remain in the single [IDF board component](../esp-idf/components/waveshare_esp_boards/); Arduino's [board_config library](../arduino/libraries/board_config/) forwards to these sources without a second copy. Preserve lowercase snake_case example names with two-digit prefixes and identical Arduino directory/sketch names.

## Product checks

From the repository root, with Python 3 and a host C compiler:

```bash
python3 -m pip install PyYAML==6.0.3
python3 examples/common/tools/validate_repo.py
python3 -m unittest discover -s examples/common/tests -v
```

The Build workflow runs these checks before calling the shared template for firmware builds and packaging. Product tests cover CH422G state, RTC, touch configuration/recovery, RS485/CAN, Wi-Fi startup and Ethernet behavior. Host tests do not establish board performance or electrical stability. Generic firmware packaging is owned by the shared template.

`validate_repo.py --selector` accepts `all`, a current example name or its exact repository-relative path. Empty/unknown selectors, empty inventories, duplicate names and mismatched Arduino names fail explicitly. This product guard is retained because the shared template's discoverer permits empty results and does not enforce all these requirements.

## Hardware and tools

After changing this product's Board Manager YAML, regenerate constants from the repository root:

```bash
python3 examples/esp-idf/components/waveshare_esp_boards/tools/generate_board.py
```

The generator also supplies Board Manager C files to the build directory during IDF CMake configuration; do not add generated board C, sdkconfig, build outputs, SDK downloads or firmware archives to source control. Only the documented, fixed and trimmed Arduino libraries are vendored. Hardware changes need schematic evidence and a description of hardware validation.

The companion TCP client is `tools/ethernet_speed.py`; see the [throughput guide](../../docs/ethernet-speed.md). The optional listener is enabled only from the screen and has no authentication, so use it on the intended test LAN. Sanitize logs before sharing them; never include credentials or private keys.
