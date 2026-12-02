"""Compile production bridge validators; reject stale, partial and unrelated traffic."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]


class Stream(c.Structure):
    _fields_ = [('count', c.c_size_t), ('mismatch', c.c_bool)]


class BridgeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        source = pathlib.Path(cls.tmp.name) / 'bridge.c'
        source.write_text('''#include "bridge_check.h"
void payload(uint32_t n, bool r, uint8_t *out) { ws_bridge_payload(n, r, out); }
void feed(ws_bridge_stream_t *s, const uint8_t *e, const uint8_t *b, size_t n)
{ ws_bridge_feed(s, e, b, n); }
bool serial_ok(const ws_bridge_stream_t *s) { return ws_bridge_serial_ok(s); }
bool can_ok(uint32_t id, bool ext, bool rtr, size_t n, const uint8_t *b, const uint8_t *e)
{ return ws_bridge_can_ok(id, ext, rtr, n, b, e); }
const char *can_error(uint32_t id, bool ext, bool rtr, size_t n, const uint8_t *b, const uint8_t *e)
{ return ws_bridge_can_error(id, ext, rtr, n, b, e); }
''')
        library = pathlib.Path(cls.tmp.name) / 'bridge.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common'), str(source), '-o', str(library)], check=True)
        cls.lib = c.CDLL(str(library))
        cls.lib.payload.argtypes = [c.c_uint32, c.c_bool, c.c_void_p]
        cls.lib.feed.argtypes = [c.POINTER(Stream), c.c_char_p, c.c_char_p, c.c_size_t]
        cls.lib.serial_ok.argtypes = [c.POINTER(Stream)]
        cls.lib.serial_ok.restype = c.c_bool
        cls.lib.can_ok.argtypes = [c.c_uint32, c.c_bool, c.c_bool, c.c_size_t, c.c_char_p, c.c_char_p]
        cls.lib.can_ok.restype = c.c_bool
        cls.lib.can_error.argtypes = cls.lib.can_ok.argtypes
        cls.lib.can_error.restype = c.c_char_p

    def payload(self, nonce=0x123abcd, reverse=False):
        out = c.create_string_buffer(8)
        self.lib.payload(nonce, reverse, out)
        return out.raw

    def serial(self, expected, chunks):
        stream = Stream()
        for chunk in chunks:
            self.lib.feed(c.byref(stream), expected, chunk, len(chunk))
        return self.lib.serial_ok(c.byref(stream))

    def test_direction_and_round_payloads_differ(self):
        self.assertEqual(self.payload(), b'C123ABCD')
        self.assertEqual(self.payload(reverse=True), b'R123ABCD')
        self.assertNotEqual(self.payload(), self.payload(0x123abce))

    def test_uart_fragmentation_is_not_a_frame_boundary(self):
        expected = self.payload()
        for split in range(9):
            self.assertTrue(self.serial(expected, [expected[:split], b'', expected[split:]]))
        self.assertTrue(self.serial(expected, [bytes([x]) for x in expected]))

    def test_serial_partial_corrupt_extra_and_stale_fail(self):
        expected = self.payload()
        for bad in (b'', expected[:7], expected + b'\r\n', b'\x00' + expected,
                    b'C123ABCX', self.payload(0x123abce), self.payload(reverse=True), expected * 100):
            self.assertFalse(self.serial(expected, [bad]), bad[:32])
        self.assertFalse(self.serial(expected, [b'garbage', expected]))

    def test_can_requires_standard_data_frame_id_and_exact_length(self):
        expected = self.payload(reverse=True)
        self.assertTrue(self.lib.can_ok(0x678, False, False, 8, expected, expected))
        for frame_id, ext, rtr, length in ((678, False, False, 8), (0x123, False, False, 8), (0x124, False, False, 8),
                                         (0x678, True, False, 8), (0x678, False, True, 8),
                                         (0x678, False, False, 0), (0x678, False, False, 7),
                                         (0x678, False, False, 9)):
            self.assertFalse(self.lib.can_ok(frame_id, ext, rtr, length, expected, expected))

    def test_can_rejects_echo_previous_round_and_corruption(self):
        expected = self.payload(reverse=True)
        for bad in (self.payload(), self.payload(0x123abce, True), b'R123ABCX', b'LS01\x00\x00\x00\x00'):
            self.assertFalse(self.lib.can_ok(0x678, False, False, 8, bad, expected))

    def test_can_diagnosis_distinguishes_id_type_length_and_payload(self):
        expected = self.payload(reverse=True)
        cases = (
            (678, False, False, 8, expected, b'ID'),
            (0x678, True, False, 8, expected, b'FRAME TYPE'),
            (0x678, False, True, 8, expected, b'FRAME TYPE'),
            (0x678, False, False, 7, expected, b'LENGTH'),
            (0x678, False, False, 8, self.payload(), b'DATA'),
            (0x678, False, False, 8, expected, None),
        )
        for frame_id, ext, rtr, length, data, reason in cases:
            self.assertEqual(self.lib.can_error(frame_id, ext, rtr, length, data, expected), reason)
            self.assertEqual(self.lib.can_ok(frame_id, ext, rtr, length, data, expected), reason is None)
