#!/usr/bin/env python3
"""Measure both TCP directions against the board's screen-started speed test."""
import argparse
import ipaddress
import socket
import struct
import time

PORT = 3333
MAX_BYTES = 32 * 1024 * 1024
IDLE_TIMEOUT = 5.0
PHASE_TIMEOUT = 120.0


def receive(sock, count, deadline):
    chunks = bytearray()
    while len(chunks) < count:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError('Receive phase exceeded its time limit')
        sock.settimeout(min(IDLE_TIMEOUT, remaining))
        chunk = sock.recv(min(65536, count - len(chunks)))
        if not chunk:
            raise ConnectionError('Peer closed before all requested bytes arrived')
        chunks.extend(chunk)
    return bytes(chunks)


def run_test(host, port=PORT, count=8 * 1024 * 1024):
    if not 1 <= count <= MAX_BYTES:
        raise ValueError('Transfer size must be between 1 byte and 32 MiB')
    with socket.create_connection((host, port), timeout=IDLE_TIMEOUT) as sock:
        sock.sendall(struct.pack('!4sI', b'WST1', count))
        data = bytes([0x5a]) * 65536
        deadline = time.monotonic() + PHASE_TIMEOUT
        sent = 0
        while sent < count:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError('Send phase exceeded its time limit')
            sock.settimeout(min(IDLE_TIMEOUT, remaining))
            chunk = data[:min(len(data), count - sent)]
            sock.sendall(chunk)
            sent += len(chunk)
        ack = receive(sock, 16, time.monotonic() + IDLE_TIMEOUT)
        magic, board_bytes, board_us = struct.unpack('!4sIQ', ack)
        if magic != b'RXOK' or board_bytes != count or not 0 < board_us <= PHASE_TIMEOUT * 1_000_000:
            raise ValueError('Invalid board receive result')
        start = time.monotonic_ns()
        deadline = time.monotonic() + PHASE_TIMEOUT
        received = 0
        while received < count:
            received += len(receive(sock, min(65536, count - received), deadline))
        peer_us = max(1, (time.monotonic_ns() - start) // 1000)
        sock.settimeout(IDLE_TIMEOUT)
        sock.sendall(struct.pack('!4sIQ', b'RXOK', received, peer_us))
        if receive(sock, 4, time.monotonic() + IDLE_TIMEOUT) != b'DONE':
            raise ValueError('Board did not confirm test completion')
    return {'bytes_each_direction': count, 'board_rx_us': board_us, 'pc_rx_us': peer_us,
            'pc_to_board_mbps': count * 8 / board_us, 'board_to_pc_mbps': count * 8 / peer_us}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('board_ip', type=ipaddress.IPv4Address, help='Ethernet IP shown on the board')
    parser.add_argument('--port', type=int, default=PORT)
    parser.add_argument('--mib', type=int, default=8, help='MiB per direction, 1..32 (default: 8)')
    args = parser.parse_args()
    if not 1 <= args.mib <= 32 or not 1 <= args.port <= 65535:
        parser.error('Use --mib 1..32 and --port 1..65535')
    try:
        result = run_test(str(args.board_ip), args.port, args.mib * 1024 * 1024)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'Test failed: {exc}\nStart TCP speed test on the screen; check cable, IP and LAN connectivity.\n')
    print(f"PC -> board: {result['pc_to_board_mbps']:.2f} Mbps (measured by board receiver)")
    print(f"Board -> PC: {result['board_to_pc_mbps']:.2f} Mbps (measured by PC receiver)")
    print(f"Received {result['bytes_each_direction']} bytes per direction. LAN TCP payload throughput; not Internet speed.")


if __name__ == '__main__':
    main()
