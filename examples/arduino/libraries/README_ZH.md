# Arduino 依赖库

[English](README.md) | [简体中文](README_ZH.md)

第一方 [board_config](board_config/README_ZH.md) 库提供本产品配置，并编译 `examples/common` 与共享 IDF 板组件中的唯一实现。请保留完整仓库；草图本身可以像模板 CI 一样复制到临时目录编译。Arduino 不使用 Board Manager 或 LVGL Adapter 托管组件。

## 固定上游版本

以下库来自相应 Arduino Library Manager 发布压缩包。保留的文件与原包逐字节一致，没有修改第三方源码或配置模板；仅保留构建输入、库元数据和全部许可声明，不导入上游 examples、demos 或完整离线 SDK。

| 库 | 版本 | 原文件数 → 保留 | 原字节数 → 保留 | 许可文件数 |
| --- | --- | ---: | ---: | ---: |
| [ESP32_Display_Panel](ESP32_Display_Panel/) | 1.0.4 | 701 → 299 | 12,658,849 → 2,368,254 | 1 |
| [lvgl](lvgl/) | 9.6.0 | 6538 → 1464 | 194,507,552 → 25,851,427 | 34 |
| [ESP32_IO_Expander](ESP32_IO_Expander/) | 1.1.1 | 42 → 27 | 134,721 → 106,184 | 1 |
| [esp-lib-utils](esp-lib-utils/) | 0.2.3 | 56 → 31 | 140,490 → 84,787 | 1 |

LVGL 9.6 还必须保留 `include/` 公开头文件：`src/lvgl_public.h` 直接引用 `../include/lvgl/lvgl.h`，因此不能只留 `src/` 和根目录头文件。嵌入字体/库的许可证也全部保留，包括 `scripts/built_in_font/font_license/`；不要直接用通用瘦身规则删除这些文件。

## 来源与许可

上游：[ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel)、[LVGL](https://github.com/lvgl/lvgl)、[ESP32_IO_Expander](https://github.com/esp-arduino-libs/ESP32_IO_Expander)、[esp-lib-utils](https://github.com/esp-arduino-libs/esp-lib-utils)。Espressif 库采用 Apache-2.0，LVGL 采用 MIT 并附带嵌入第三方许可；本仓库的 Apache-2.0 不替代这些上游许可。

原发布压缩包 SHA-256（压缩包本身不纳入仓库）：

- ESP32_Display_Panel 1.0.4: `39eec79d5b518bd1e223f5f1ae341c0cb0f5b7af5db111888507b3317fc01a59`
- lvgl 9.6.0: `6f79292304c4d99b3ce64779c01e1d05bca6a3da371eedafa8d2c95e1a318956`
- ESP32_IO_Expander 1.1.1: `e0e9ae44eb5686ef49d2e19fd996aa2e32b85c2e1385110c74e91be3f97b1127`
- esp-lib-utils 0.2.3: `088926c5a202d972cc9affe1e364d3da909ef906af0f3dfde8f882fcf993a3e6`
