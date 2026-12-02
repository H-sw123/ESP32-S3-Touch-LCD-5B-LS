# 以太网连通性和吞吐量

[English](ethernet-speed.md) | [简体中文](ethernet-speed_ZH.md)

拿到 DHCP 地址说明控制器、链路和 DHCP 交换基本正常，不等于长时间数据收发稳定，也不能证明实际网速或互联网连通。综合示例提供独立的局域网双向 TCP 测试；屏幕和电脑显示每个方向的接收端吞吐量。

## 操作

1. 板子和电脑接入同一局域网，优先将电脑也接网线，避免电脑 Wi-Fi 成为瓶颈。
2. 等待自动测试结束，打开 `Tools / Details` → `Ethernet`，点 `TCP speed test`。自动测试结束会关闭以太网，该按钮会重新建立链路、获取 DHCP 后启动测速；也可用 `Run test / Refresh` 单独检查网络。
3. 屏幕出现 `TCP ready` 后，在电脑的仓库根目录运行下面的命令，输入屏幕上的以太网 IP。Python 3 脚本仅使用标准库，不需要额外安装依赖。

Linux Bash：

```bash
read -r -p "Board Ethernet IP: " board_ip
python3 examples/common/tools/ethernet_speed.py "$board_ip"
```

Windows PowerShell（已安装 Python 3）：

```powershell
$boardIp = Read-Host "Board Ethernet IP"
py .\examples\common\tools\ethernet_speed.py $boardIp
```

4. 默认先从电脑向板子传 8 MiB，再从板子向电脑传 8 MiB。两端均显示 `PC -> Board` 和 `Board -> PC` 的 Mbps，屏幕同时显示进度和传输量。可用 `--mib 16` 调整每方向的传输量，允许 1–32 MiB。
5. `Stop` 可取消等待或传输；结束后再次点 `TCP speed test` 可重新测试。

这是配套脚本协议，不兼容 iperf/iperf3。电脑仅主动连接板子，不启动监听服务器。板子仅在按钮触发后监听自己的以太网地址 TCP 3333 端口，处理一次连接就关闭；启动后等待电脑最多 60 秒，收发无进展最多 5 秒，每个数据方向最多 120 秒。断线、取消、错误协议、超时和接收量不符都不能得到成功结果。

## 读数含义

- `PC -> Board`：板端实际收到全部数据的字节数及接收耗时计算。
- `Board -> PC`：电脑实际收到全部数据后回传接收字节数和耗时，板端核对后显示；不把写入 TCP 发送缓冲区的速度当作接收速度。
- Mbps 为十进制兆比特/秒；MiB/KiB 是二进制数据量。计算公式为 `字节数 × 8 / 接收微秒数`。
- 测试测量内存中的 TCP 有效载荷吞吐，保留屏幕和触摸工作；它不是宽带测速，不测 SD 文件速度，也不测 UDP 丢包率或逐字节应用数据校验。TCP 重传开销会反映在最终吞吐量里。
- W5500 支持 10/100 Mbps 链路，本产品目前通过 20 MHz SPI 传数据，实际单方向吞吐还受 SPI 协议开销、驱动轮询、TCP 窗口、CPU 和显示负载影响。不能期待屏幕显示 100 Mbps，也不预先规定未经实测的合格阈值。

## 资源与验证

网络传输由原测试 worker 串行处理；测速时不能同时进行 SD 操作，避免共享 SPI 冲突。背光 IO 回读检查继续执行；用户可以操作触摸 UI 或取消测试。串口标签为 `ws_ethernet`。

ESP-IDF 和 Arduino 共用 `examples/common/ethernet_speed.c`。自动化测试通过实际本机 TCP 连接，将该 C 服务端与正式 Python 脚本配对，覆盖双向接收量、结果计算、端口重用、断线、等待/收发超时、取消、非法请求和接收确认错误。这些回环测试只验证软件协议，不代表开发板实际速率；实测必须烧录新版并接入板子。
