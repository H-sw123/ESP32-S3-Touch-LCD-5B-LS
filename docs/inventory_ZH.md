# 盘点与名称映射

[English](inventory.md) | [简体中文](inventory_ZH.md)

## 本次模板整改盘点（2026-11-25）

当前为 1 个第一方 IDF 项目、1 个 Arduino 草图，名称都为 `01_board_test`。本次未新增或复制示例；Arduino 已迁入模板要求的 examples 子目录，下方 0 → 1 的记录属于最初创建过程。原理图已原样移至 `hardware/schematic/ESP32-S3-Touch-LCD-5-LS-Schematic-V1.2.pdf`。Arduino 已通过 `board_config` 库使用唯一共享源码，模板发现器识别 IDF 两版本两项及 Arduino 一项。Build 调用模板前先运行产品测试及严格选择器校验，保留未知/空选择器和重复名称报错。四个固定版本第三方库已裁剪导入，上游 examples 未纳入。

## 初始创建记录

修改前仓库只有初始化 README 和用户提供的原理图；没有原始产品源码。

| 分类 | 修改前 | 修改后维护数量 | 处理 |
| --- | ---: | ---: | --- |
| 第一方 ESP-IDF 项目 | 0 | 1 | 按需求新建综合测试 |
| 第一方 Arduino 草图 | 0 | 1 | 按需求新建综合测试 |
| 第三方 / 捆绑库内部 examples | 0 | 0 | 下载依赖只在忽略目录，不进入矩阵 |
| 离线组件 | 0 | 0 | 使用在线精确依赖 |
| 工厂二进制 | 0 | 0 | 没有导入 |
| 备份、弃用、重复示例 | 0 | 0 | 没有创建旧入口 |

修改前已报告映射：

| 当前名称 | 目标名称 |
| --- | --- |
| 无（新建 ESP-IDF） | `examples/esp-idf/01_board_test` |
| 无（新建 Arduino） | `examples/arduino/examples/01_board_test/01_board_test.ino` |

这是 0 → 1 + 1 的明确新增，不是重命名遗漏导致数量变化。两个框架内名称各自唯一；名称选择器要求先指定框架。

规范正则采用需求文字含义：`^[0-9]{2}_[a-z0-9]+(?:_[a-z0-9]+)*$`。原请求中 Markdown 吞掉下划线后的表达式未按字面采用。

发现器在框架目录扫描项目入口，忽略 components、managed_components、libraries、third_party、vendor、backup、archive、deprecated、factory、firmware 和 build 目录。维护矩阵是 IDF 两版本两项、Arduino 一项；所有三个构建都使用显示。

外部下载的原厂 Demo 只参与审计，不属于本仓库初始盘点，也未变成仓库第一方项目。

后续用户增加 `examples/esp-idf/components/TOUCH/` 的三个原始参考文件。原路径和内容保留，分类为未接入构建的历史参考组件，不是新增示例或公共板组件。项目只通过 `EXTRA_COMPONENT_DIRS` 加载 `waveshare_esp_boards`；第一方仍为 1 个 IDF 项目和 1 个 Arduino 草图，名称不变。验证器对原始参考文件保留格式，但继续扫描公开内容。
