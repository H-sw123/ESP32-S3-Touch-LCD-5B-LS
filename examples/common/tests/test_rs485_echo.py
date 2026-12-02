"""Exercise the production byte echo engine with fragmented UART transactions."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest
from collections import deque

ROOT = pathlib.Path(__file__).resolve().parents[3]
Read = c.CFUNCTYPE(c.c_int, c.c_void_p, c.POINTER(c.c_uint8), c.c_size_t)
Write = c.CFUNCTYPE(c.c_int, c.c_void_p, c.POINTER(c.c_uint8), c.c_size_t)
Drain = c.CFUNCTYPE(c.c_bool, c.c_void_p, c.c_size_t)


class EchoTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        source = pathlib.Path(cls.tmp.name) / 'echo.c'
        source.write_text('''#include "rs485_echo.h"
static ws_echo_t state;
void reset(void) { memset(&state, 0, sizeof(state)); }
int poll(int (*read)(void *, uint8_t *, size_t),
         int (*write)(void *, const uint8_t *, size_t), bool (*drain)(void *, size_t))
{
    ws_echo_io_t io = {.read = read, .write = write, .drain = drain};
    return ws_echo_poll(&state, &io);
}
uint64_t rx(void) { return state.rx_bytes; }
uint64_t tx(void) { return state.tx_bytes; }
unsigned errors(void) { return state.errors; }
''')
        library = pathlib.Path(cls.tmp.name) / 'echo.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common'), str(source), '-o', str(library)], check=True)
        cls.lib = c.CDLL(str(library))
        cls.lib.poll.argtypes = [Read, Write, Drain]
        cls.lib.rx.restype = cls.lib.tx.restype = c.c_uint64

    def setUp(self):
        self.lib.reset()
        self.chunks = deque()
        self.output = bytearray()
        self.drains = []
        self.write_limit = 4096
        self.write_calls = 0
        self.fail_write_at = 0
        self.drain_ok = True
        self.read_cb, self.write_cb, self.drain_cb = Read(self.read), Write(self.write), Drain(self.drain)

    def read(self, context, destination, capacity):
        if not self.chunks:
            return 0  # quiet interval
        chunk = self.chunks.popleft()
        if chunk is None:
            return -1
        if len(chunk) > capacity:
            self.chunks.appendleft(chunk[capacity:])
            chunk = chunk[:capacity]
        for n, byte in enumerate(chunk):
            destination[n] = byte
        return len(chunk)

    def write(self, context, data, length):
        self.write_calls += 1
        if self.write_calls == self.fail_write_at:
            return 0
        length = min(length, self.write_limit)
        self.output.extend(data[:length])
        return length

    def drain(self, context, length):
        self.drains.append(length)
        return self.drain_ok

    def poll(self):
        return self.lib.poll(self.read_cb, self.write_cb, self.drain_cb)

    def receive_all(self, *chunks):
        self.chunks.extend(chunks)
        while self.chunks:
            self.poll()

    def test_binary_echo_has_no_prefix_suffix_or_text_conversion(self):
        payload = bytes(range(256)) * 4 + b'\0\r\nHello\xff'
        self.receive_all(payload)
        self.assertEqual(self.output, b'')
        self.assertEqual(self.poll(), 2)  # WS_ECHO_SENT
        self.assertEqual(self.output, payload)
        self.assertEqual(self.lib.rx(), len(payload))
        self.assertEqual(self.lib.tx(), len(payload))
        self.assertEqual(self.lib.errors(), 0)
        self.assertEqual(self.poll(), 0)
        self.assertEqual(self.output, payload)  # no repeated echo

    def test_fragmented_reads_wait_for_quiet_before_transmitting(self):
        for chunk in (b'a', b'\x00\xff', b'bc', b'\r\n'):
            self.receive_all(chunk)
            self.assertEqual(self.output, b'')
        self.assertEqual(self.poll(), 2)
        self.assertEqual(self.output, b'a\x00\xffbc\r\n')
        self.receive_all(b'next')
        self.assertEqual(self.poll(), 2)
        self.assertEqual(self.output, b'a\x00\xffbc\r\nnext')

    def test_exact_capacity_echoes_but_oversize_burst_is_rejected_whole(self):
        self.receive_all(b'Z' * 4096)
        self.assertEqual(self.poll(), 2)
        self.assertEqual(self.output, b'Z' * 4096)
        self.setUp()
        self.receive_all(b'Z' * 4097)
        self.assertEqual(self.poll(), 4)  # WS_ECHO_OVERFLOW
        self.assertEqual(self.output, b'')
        self.assertEqual(self.lib.errors(), 1)
        self.receive_all(b'ok')
        self.assertEqual(self.poll(), 2)
        self.assertEqual(self.output, b'ok')

    def test_partial_writes_preserve_order_without_duplicate_bytes(self):
        self.write_limit = 3
        self.receive_all(b'0123456789')
        self.assertEqual(self.poll(), 2)
        self.assertEqual(self.output, b'0123456789')
        self.assertEqual(self.drains, [10])

    def test_failed_write_never_retries_a_possibly_sent_burst(self):
        self.write_limit = 3
        self.fail_write_at = 2
        self.receive_all(b'0123456789')
        self.assertEqual(self.poll(), 5)
        self.assertEqual(self.output, b'012')
        self.assertEqual(self.lib.tx(), 3)
        self.assertEqual(self.lib.errors(), 1)
        self.assertEqual(self.poll(), 0)
        self.assertEqual(self.output, b'012')

    def test_tx_timeout_is_not_counted_as_completed(self):
        self.drain_ok = False
        self.receive_all(b'abc')
        self.assertEqual(self.poll(), 6)
        self.assertEqual(self.lib.tx(), 0)
        self.assertEqual(self.lib.errors(), 1)
        self.assertEqual(self.poll(), 0)

    def test_read_error_does_not_echo_a_truncated_burst(self):
        self.receive_all(b'abc')
        self.chunks.append(None)
        self.assertEqual(self.poll(), 3)
        self.receive_all(b'tail of invalid burst')
        self.assertEqual(self.poll(), 0)
        self.assertEqual(self.output, b'')
        self.assertEqual(self.lib.errors(), 1)
