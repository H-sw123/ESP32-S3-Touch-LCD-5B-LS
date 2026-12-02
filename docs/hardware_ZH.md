# 硬件依据与板定义

[English](hardware.md) | [简体中文](hardware_ZH.md)

主要依据为[定制板 V1.2 原理图](../hardware/schematic/ESP32-S3-Touch-LCD-5-LS-Schematic-V1.2.pdf)，原文件内容保持不变。它与商品标准板不完全相同，尤其增加 W5500 和 ETH_RST。

交叉参考：

- [原厂产品页](https://www.waveshare.net/shop/ESP32-S3-Touch-LCD-5.htm)
- [原厂 Wiki](https://www.waveshare.net/wiki/ESP32-S3-Touch-LCD-5)
- [官方原始 Demo](https://files.waveshare.net/wiki/ESP32-S3-Touch-LCD-5/ESP32-S3-Touch-LCD-5-Demo.zip)，只作为外部证据，未复制其库或示例目录到仓库。
- [ESP32_Display_Panel 1.0.4](https://github.com/esp-arduino-libs/ESP32_Display_Panel/tree/v1.0.4)

## 已核对接线

| 功能 | 芯片 / 信号 | ESP32 GPIO / 扩展器 |
| --- | --- | --- |
| 主控 | ESP32-S3-WROOM-1-N16R8 | 16 MB Flash、8 MB OPI PSRAM |
| I2C | SDA / SCL | 8 / 9 |
| RGB 控制 | HSYNC / VSYNC / DE / PCLK | 46 / 3 / 5 / 7 |
| RGB 蓝 | B3…B7 | 14、38、18、17、10 |
| RGB 绿 | G2…G7 | 39、0、45、48、47、21 |
| RGB 红 | R3…R7 | 1、2、42、41、40 |
| 触摸 | GT911（原厂 Demo 确认），INT | 4；复位期间拉低以选择 0x5d，随后恢复输入，运行采用轮询 |
| RTC | PCF85063，7-bit 0x51 | 共用 I2C |
| IO 扩展 | CH422G | 配置地址 0x24，输出地址 0x38，IO 回读地址 0x26（7-bit） |
| 扩展输出 | 触摸复位 / 背光 / LCD 复位 | EXIO1 / EXIO2 / EXIO3 |
| SPI | MOSI / SCLK / MISO | 11 / 12 / 13，SD 与 W5500 共用 |
| SD | CS | EXIO4，低有效 |
| 以太网 | W5500 CS / RESET | GPIO6 / EXIO6 |
| 以太网中断 | ETH_INT | 引出到接头的 RXD2 网络；未连接 ESP32，使用驱动轮询 |
| RS485 | SP3485、自动方向电路 | TX44 / RX43，无额外 RTS |
| CAN | TJA1051T/3 | TX15 / RX16；检查板上终端开关与对端终端 |
| USB | D- / D+ | 19 / 20，USB Serial/JTAG 控制台 |

RS485 采用 UART 普通模式，SP3485 的 DE/RE 由 U5、Q1、R26、C13、D7 自动方向电路控制，没有独立 GPIO/RTS 可提前使能驱动器。按用户要求默认使用 115200 8N1；屏幕仍可选择 9600 作对照，之前 115200 首字节乱码需另行实机复验。速率切换串行交给测试任务执行，清除旧速率接收缓存；详细边界见 [RS485 排查](rs485_ZH.md)。

用户确认 Q1 实装为 **BSS138LT1G，打字 J1**。该型号依据用户提供的实物信息记录，原理图符号旁未注明型号。

电源、充电器和可选 PoE 为硬件电路；原理图未给出可读取的电池电压 ADC 或充电状态输入，因此不伪造电量/充电测试。未证明连接到空闲外设的扩展器引脚不提供任意翻转按钮。

## 显示配置和待确认项

当前板定义为 1024×600、RGB565、16 数据线、PCLK 28 MHz、下降沿、H PW/BP/FP = 20/140/80、V PW/BP/FP = 5/18/20，不旋转、不镜像。触摸目标范围为 1024×600；这些值来自当前产品 YAML 与生成头文件。

两框架从同一份产品 YAML 生成硬件常量。当前时序是定制板设置，不应套用标准 5B 的预设时序或早期 Demo 数值。

ESP-IDF：三个 PSRAM framebuffer（RGB565 共 3,686,400 字节）、1024×10 像素 bounce buffer；Adapter 使用 `TRIPLE_PARTIAL`，启动时核对 framebuffer 数量。Arduino：一个 RGB framebuffer、一个 1024×40 RGB565 LVGL 绘图 buffer（81,920 字节）；RGB flush 同步复制，`loop()` 唯一调用 LVGL timer，`millis()` 提供 tick。

## Board Manager 与产品 glue

唯一公共 IDF 组件是 `examples/esp-idf/components/waveshare_esp_boards`。YAML 声明命名资源 `i2c_control`、`spi_storage_eth`、`uart_rs485`、`display_lcd`、`lcd_touch`。CMake 通过托管 Board Manager 的真实生成器为当前 IDF 生成 C，产物只在 `build/board_config` 下；所有示例通过 `EXTRA_COMPONENT_DIRS` 使用同一组件。

LCD 和触摸由 Board Manager 建立并取得句柄。LCD/触摸声明为延迟初始化，先完成 CH422G 时序，再分别初始化；产品工厂回调仅选择 GT911 驱动。LVGL task、锁、flush、绘图 buffer 和触摸注册均由 Adapter 负责。公共板组件本身不依赖 LVGL，只有显示应用依赖 Adapter。

以下 glue 保留的原因是本产品组合和原生 Board Manager 支持边界：

1. CH422G 多地址写协议、完整输出状态、LCD/GT911/W5500 复位与背光顺序。`waveshare_expander.c` 是两框架共用的唯一状态所有者，初始化和运行期共用同一缓存/互斥锁；修改一位时发送完整字节，保留其他所有位。拒绝重复初始化和操作未定义产品引脚。测试任务空闲时约每秒回读一次 IO，长测试期间检查会延后；出现不一致时记录期望值/实测值，恢复完整配置和输出，再回读确认。通信失败和恢复失败明确记入串口日志，健康状态不重复写输出。详见[背光排查](backlight_ZH.md)。
2. SD 片选在扩展器，原生 SDSPI CS 参数只能填 GPIO。本仓库先停止并卸载以太网驱动、删除 RX 任务，发送 SD 上电所需的至少 74 个空闲时钟，再拉低 EXIO4；挂载、只读访问、卸载后拉高并补充释放 MISO 的时钟；片选恢复失败或卸载失败时锁住以太网入口，SD 成功释放总线后才允许重建以太网，不要求 SD 挂载或文件读取通过；无卡时也会完成片选释放再测试网口。这是串行测试，不是可同时访问 SD 与 Ethernet 的通用文件服务。
3. W5500 外部复位、轮询中断、唯一 MAC 派生、DHCP 接口组合。
4. PCF85063 寄存器诊断、启动时无效时间的出厂默认值初始化、用户触摸校时和走秒检查；RS485 自动方向测试；Board Manager 未提供的 TWAI 节点使用新驱动。
5. GT911 配置区的产品分辨率更新，基于实际屏的已有参数，仅修改 X/Y 范围及校验和/Fresh。配置事务与触摸读取互斥；Board Manager 仍负责触摸驱动和句柄，产品 glue 不复制驱动。参考与操作见[触摸配置更新](touch-config_ZH.md)。

上述产品硬件常量保存在组件内，`examples/common` 为跨框架共享的测试逻辑及 UI，不是第二套板组件。Arduino 使用官方 ESP32_Display_Panel 的自定义板机制和自己的 I2C/显示初始化，不使用、也不声称使用 IDF managed Board Manager 或 Adapter。Arduino 常量从同份 YAML 生成，避免手工分叉引脚。
