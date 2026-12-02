# Ethernet connectivity and throughput

[English](ethernet-speed.md) | [简体中文](ethernet-speed_ZH.md)

A DHCP address establishes basic controller, link and DHCP operation. It does not demonstrate sustained transfer, Internet access or actual throughput. The example provides a separate bidirectional LAN TCP test that reports each receiver's measured rate.

## Run the test

1. Connect the board and computer to the same LAN. Prefer wired Ethernet for the computer to avoid a Wi-Fi bottleneck.
2. After the automatic round, open `Tools / Details` → `Ethernet` → `TCP speed test`. The button restarts Ethernet and obtains DHCP because the automatic round closes the driver. `Run test / Refresh` checks connectivity separately.
3. Once `TCP ready` appears, run the companion Python 3 standard-library script from the repository root, using the board address shown on screen.

Linux Bash:

```bash
read -r -p "Board Ethernet IP: " board_ip
python3 examples/common/tools/ethernet_speed.py "$board_ip"
```

Windows PowerShell:

```powershell
$boardIp = Read-Host "Board Ethernet IP"
py .\examples\common\tools\ethernet_speed.py $boardIp
```

4. By default, send 8 MiB computer-to-board, then 8 MiB board-to-computer. Both ends show `PC -> Board` and `Board -> PC` Mbps; the display also shows progress and byte counts. `--mib 16` changes the size; 1–32 MiB per direction is accepted.
5. `Stop` cancels waiting or transferring. Start another test with the same button.

This is a companion protocol, not iperf/iperf3. The computer initiates the connection. Only after the button is pressed does the board listen on its Ethernet address, TCP port 3333, for one connection. Limits are 60 seconds awaiting connection, five seconds without transfer progress and 120 seconds per direction. Disconnects, cancellation, protocol errors, timeouts and incorrect receive counts do not pass.

## Interpret results

- Computer-to-board uses the board's actual receive count and receive duration.
- Board-to-computer uses the computer's complete receive count and duration, returned to and verified by the board. Filling a TCP send buffer is not counted as completed reception.
- Mbps uses decimal megabits per second; MiB/KiB are binary byte quantities. The formula is `bytes × 8 / receive microseconds`.
- The test measures in-memory TCP payload throughput while display/touch remain active. It does not measure broadband, SD file transfer, UDP loss or application-level byte-for-byte correctness. TCP retransmission costs affect the rate.
- W5500 supports 10/100 Mbps links, but this product uses 20 MHz SPI. SPI overhead, polling, TCP windows, CPU and display load constrain throughput. Do not expect 100 Mbps or invent a pass threshold without measurements.

## Resources and validation

The existing test worker serializes network transfer and SD access because they share SPI. Backlight readback continues, and the UI remains available for cancellation. Serial logging uses `ws_ethernet`.

Both frameworks share `examples/common/ethernet_speed.c`. Host tests pair the production C server with the Python client over real local TCP, covering transfer counts, rates, port reuse, disconnects, waiting/transfer timeouts, cancellation, invalid requests and invalid acknowledgements. These tests verify the protocol, not the board's measured speed.
