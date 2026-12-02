# 产品共享诊断

[English](README.md) | [简体中文](README_ZH.md)

ESP-IDF 和 Arduino 编译本目录中的同一套诊断引擎和 UI。硬件定义及产品 glue 保留在唯一的 [IDF 板组件](../esp-idf/components/waveshare_esp_boards/)；Arduino 的 [board_config 库](../arduino/libraries/board_config/README_ZH.md) 转接原实现，不复制第二套源码。示例名使用两位数字前缀及小写 snake_case，Arduino 文件夹和草图同名。

## 产品检查

在仓库根目录运行，需要 Python 3 和主机 C 编译器：

```bash
python3 -m pip install PyYAML==6.0.3
python3 examples/common/tools/validate_repo.py
python3 -m unittest discover -s examples/common/tests -v
```

Build 工作流先执行这些检查，再调用共享模板编译和打包固件。产品测试覆盖 CH422G 状态、RTC、触摸配置/恢复、RS485/CAN、Wi-Fi 启动和以太网行为。主机测试不代表开发板性能或电气稳定性验收；通用固件打包由共享模板负责。

`validate_repo.py --selector` 支持 `all`、当前示例名或精确的仓库相对路径。空/未知选择器、空盘点、重复名称和 Arduino 名称不一致均明确报错。保留此产品校验步骤，是因为共享模板发现器允许空结果，尚未覆盖这些严格要求。

## 硬件与工具

修改本产品 Board Manager YAML 后，在仓库根目录重新生成常量：

```bash
python3 examples/esp-idf/components/waveshare_esp_boards/tools/generate_board.py
```

生成器也在 IDF CMake 配置期间把 Board Manager C 文件写到构建目录；生成代码、sdkconfig、构建产物、SDK 下载和固件压缩包不加入源码管理。只有清单中固定版本并裁剪过的 Arduino 库随仓库提供。硬件变更应附原理图依据和实机验证说明。

TCP 配套客户端为 `tools/ethernet_speed.py`，用法见[测速说明](../../docs/ethernet-speed_ZH.md)。监听仅由屏幕操作开启，没有认证，供预定的测试局域网使用。共享日志前移除敏感信息，不包含凭据或私钥。
