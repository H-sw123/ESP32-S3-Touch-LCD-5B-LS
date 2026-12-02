"""Real loopback TCP between the production C server and production Python peer."""
import pathlib
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'examples/common/tools'))
from ethernet_speed import run_test, receive


class EthernetSpeedTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.program = str(pathlib.Path(cls.tmp.name) / 'speed')
        subprocess.run(['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'examples/common'), str(ROOT / 'examples/common/tests/host_speed.c'),
                        str(ROOT / 'examples/common/ethernet_speed.c'), '-o', cls.program],
                       check=True, capture_output=True, text=True)

    def start(self, phase_ms=3000, cancel_ms=0, port=None):
        if port is None:
            with socket.socket() as sock:
                sock.bind(('127.0.0.1', 0))
                port = sock.getsockname()[1]
        proc = subprocess.Popen([self.program, str(port), str(phase_ms), str(cancel_ms)],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        def cleanup():
            if proc.poll() is None:
                proc.terminate()
            proc.communicate(timeout=5)
        self.addCleanup(cleanup)
        self.assertTrue(select.select([proc.stdout], [], [], 5)[0], 'Server did not become ready')
        self.assertEqual(proc.stdout.readline().strip(), 'READY')
        return proc, port

    def finish(self, proc, expected):
        out, err = proc.communicate(timeout=5)
        self.assertEqual(proc.returncode, 0, err)
        result = tuple(map(int, out.split()))
        self.assertEqual(result[0], expected, result)
        if expected:
            self.assertEqual(result[1], 0, 'Partial test must not report a complete transfer')
        return result

    def test_bidirectional_byte_counts_and_receiver_rates(self):
        proc, port = self.start()
        result = run_test('127.0.0.1', port, 131071)
        code, count, board_us, pc_us = self.finish(proc, 0)
        self.assertEqual(count, result['bytes_each_direction'])
        self.assertEqual(board_us, result['board_rx_us'])
        self.assertEqual(pc_us, result['pc_rx_us'])
        self.assertGreater(result['pc_to_board_mbps'], 0)
        self.assertGreater(result['board_to_pc_mbps'], 0)
        # Immediately reuse the port; a finished test must close both sockets.
        proc, port = self.start(port=port)
        run_test('127.0.0.1', port, 4097)
        self.finish(proc, 0)

    def test_bad_protocol_and_oversized_requests_rejected(self):
        for header in (b'BAD!\0\0\0\x01', struct.pack('!4sI', b'WST1', 0),
                       struct.pack('!4sI', b'WST1', 32 * 1024 * 1024 + 1)):
            proc, port = self.start()
            with socket.create_connection(('127.0.0.1', port), timeout=2) as peer:
                peer.sendall(header)
                self.finish(proc, 4)

    def test_disconnect_and_idle_client_cannot_report_success(self):
        proc, port = self.start()
        with socket.create_connection(('127.0.0.1', port), timeout=2) as peer:
            peer.sendall(struct.pack('!4sI', b'WST1', 4096) + b'x')
        self.finish(proc, 3)
        proc, port = self.start()
        with socket.create_connection(('127.0.0.1', port), timeout=2):
            self.finish(proc, 2)

    def test_wait_timeout_and_cancel_without_peer(self):
        proc, _ = self.start()
        self.finish(proc, 2)
        proc, _ = self.start(cancel_ms=150)
        self.finish(proc, 1)

    def test_cancel_during_receive_and_absolute_phase_limit(self):
        for phase_ms, cancel_ms, expected in ((3000, 150, 1), (150, 0, 2)):
            proc, port = self.start(phase_ms, cancel_ms)
            with socket.create_connection(('127.0.0.1', port), timeout=2) as peer:
                peer.sendall(struct.pack('!4sI', b'WST1', 4096) + b'x')
                self.finish(proc, expected)

    def test_receiver_ack_must_confirm_full_count_and_valid_duration(self):
        for count, duration in ((1023, 1000), (1024, 0), (1024, 4_000_000)):
            proc, port = self.start()
            with socket.create_connection(('127.0.0.1', port), timeout=2) as peer:
                peer.sendall(struct.pack('!4sI', b'WST1', 1024) + b'x' * 1024)
                receive(peer, 16 + 1024, time.monotonic() + 2)
                peer.sendall(struct.pack('!4sIQ', b'RXOK', count, duration))
                self.finish(proc, 4)
