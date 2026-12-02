"""Exercise production RTC parsing and transactions against simulated registers."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
COMPONENT = ROOT / 'examples/esp-idf/components/waveshare_esp_boards'


class Time(c.Structure):
    _fields_ = [(name, c.c_int) for name in ('year', 'month', 'day', 'hour', 'minute', 'second')]


class Snapshot(c.Structure):
    _fields_ = [('time', Time), ('raw', c.c_uint8 * 11)] + [
        (name, c.c_bool) for name in ('oscillator_stopped', 'clock_stopped', 'external_test', 'valid_calendar')]


Transfer = c.CFUNCTYPE(c.c_int, c.c_uint8, c.POINTER(c.c_uint8), c.c_size_t, c.POINTER(c.c_uint8), c.c_size_t)


class RtcTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        library = str(pathlib.Path(cls.tmp.name) / 'rtc.so')
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common/tests/host_stubs'), '-I' + str(COMPONENT / 'include'),
                        str(COMPONENT / 'waveshare_rtc.c'), '-o', library],
                       check=True, capture_output=True, text=True)
        cls.lib = c.CDLL(library)
        cls.lib.ws_rtc_parse.argtypes = [c.c_char_p, c.POINTER(Time)]
        cls.lib.ws_rtc_parse.restype = c.c_bool
        cls.lib.ws_rtc_read.argtypes = [Transfer, c.POINTER(Snapshot)]
        cls.lib.ws_rtc_set.argtypes = [Transfer, c.POINTER(Time)]
        cls.lib.ws_rtc_initialize.argtypes = [Transfer, c.POINTER(c.c_bool)]
        cls.lib.ws_rtc_seconds.argtypes = [c.POINTER(Time)]
        cls.lib.ws_rtc_seconds.restype = c.c_uint32

    def setUp(self):
        self.registers = bytearray(18)
        self.calls = []
        self.fail_call = 0
        self.fail_after_write = False
        self.transfer = Transfer(self.bus)

    def bus(self, address, tx, tx_n, rx, rx_n):
        payload = bytes(tx[:tx_n])
        self.calls.append((address, payload, rx_n))
        fail = len(self.calls) == self.fail_call
        if fail and not self.fail_after_write:
            return -1
        if address != 0x51 or not tx_n:
            return -1
        if rx_n:
            for n in range(rx_n):
                rx[n] = self.registers[payload[0] + n]
        else:
            self.registers[payload[0]:payload[0] + tx_n - 1] = payload[1:]
        return -1 if fail else 0

    def read(self):
        result = Snapshot()
        self.assertEqual(self.lib.ws_rtc_read(self.transfer, c.byref(result)), 0)
        return result

    def set_time(self, time=None):
        return self.lib.ws_rtc_set(self.transfer, c.byref(time or Time(2026, 10, 12, 18, 30, 45)))

    def test_calendar_and_input_validation(self):
        value = Time()
        for text in (b'20000229000000', b'20240229235959', b'20991231235959'):
            self.assertTrue(self.lib.ws_rtc_parse(text, c.byref(value)), text)
        for text in (b'', b'2026101218304', b'202610121830450', b'20261012xx3045',
                     b'20260229183045', b'20260431183045', b'20261301183045',
                     b'20261012243045', b'20261012186045', b'20261012183060', b'21000101000000'):
            self.assertFalse(self.lib.ws_rtc_parse(text, c.byref(value)), text)
        self.assertNotEqual(self.set_time(Time(2026, 2, 29, 12, 0, 0)), 0)
        self.assertEqual(self.calls, [])

    def test_set_clears_os_and_preserves_other_configuration(self):
        self.registers[:] = bytes([0xa7, 0x8a, 0x35, 0x73, 0x80] + [0] * 13)
        self.registers[11:] = b'\x10\x20\x30\x40\x50\x60\x70'
        original = self.registers[:]
        self.assertEqual(self.set_time(), 0)
        self.assertEqual(self.registers[0], 5)
        self.assertEqual(self.registers[1:4], original[1:4])
        self.assertEqual(self.registers[11:], original[11:])
        self.assertEqual(self.registers[4:11], bytes.fromhex('45 30 18 12 01 10 26'))
        result = self.read()
        self.assertTrue(result.valid_calendar)
        self.assertFalse(result.oscillator_stopped or result.clock_stopped or result.external_test)
        self.assertEqual(self.calls[1][1], b'\x00\x25')

    def test_read_only_reports_os_stop_and_invalid_bcd(self):
        self.assertEqual(self.set_time(), 0)
        self.registers[0] |= 0xa0
        self.registers[4] |= 0x80
        before = self.registers[:]
        self.calls.clear()
        result = self.read()
        self.assertTrue(result.oscillator_stopped and result.clock_stopped and result.external_test)
        self.assertEqual(self.registers, before)
        self.assertEqual(self.calls, [(0x51, b'\x00', 11)])
        self.registers[5] = 0x1a
        self.assertFalse(self.read().valid_calendar)
        self.registers[5] = 0
        self.registers[10] = 0xfa
        self.assertFalse(self.read().valid_calendar)

    def test_twelve_hour_decode(self):
        self.assertEqual(self.set_time(), 0)
        self.registers[0] |= 2
        for raw, expected in ((0x12, 0), (0x32, 12), (0x21, 13), (0x11, 11)):
            self.registers[6] = raw
            result = self.read()
            self.assertTrue(result.valid_calendar)
            self.assertEqual(result.time.hour, expected)
        self.registers[6] = 0
        self.assertFalse(self.read().valid_calendar)

    def test_write_failures_attempt_restart_and_never_claim_success(self):
        for fail_at in (2, 3, 4):
            for after_write in (False, True):
                self.setUp()
                self.registers[0] = 1
                self.fail_call = fail_at
                self.fail_after_write = after_write
                self.assertNotEqual(self.set_time(), 0)
                self.assertEqual(self.calls[-1][1], b'\x00\x01')
                if fail_at != 4 or after_write:
                    self.assertFalse(self.registers[0] & 0x20)

    def test_read_failure_does_not_write(self):
        self.fail_call = 1
        self.assertNotEqual(self.set_time(), 0)
        self.assertEqual(len(self.calls), 1)
        self.calls.clear()
        self.assertNotEqual(self.lib.ws_rtc_read(self.transfer, c.byref(Snapshot())), 0)

    def test_elapsed_time_across_calendar_rollovers(self):
        for before, after in ((Time(2026, 12, 31, 23, 59, 59), Time(2027, 1, 1, 0, 0, 1)),
                              (Time(2024, 2, 28, 23, 59, 59), Time(2024, 2, 29, 0, 0, 1)),
                              (Time(2026, 2, 28, 23, 59, 59), Time(2026, 3, 1, 0, 0, 1))):
            self.assertEqual(self.lib.ws_rtc_seconds(c.byref(after)) - self.lib.ws_rtc_seconds(c.byref(before)), 2)

    def test_startup_initializes_invalid_clock_to_factory_time(self):
        for fault in ('os', 'stop', 'calendar', 'external'):
            self.setUp()
            self.assertEqual(self.set_time(), 0)
            if fault == 'os':
                self.registers[4] |= 0x80
            elif fault == 'stop':
                self.registers[0] |= 0x20
            elif fault == 'external':
                self.registers[0] |= 0x80
            else:
                self.registers[9] = 0
            initialized = c.c_bool()
            self.assertEqual(self.lib.ws_rtc_initialize(self.transfer, c.byref(initialized)), 0)
            self.assertTrue(initialized.value)
            result = self.read()
            self.assertTrue(result.valid_calendar)
            self.assertEqual(tuple(getattr(result.time, name) for name, _ in Time._fields_), (2026, 1, 1, 0, 0, 0))

    def test_startup_preserves_valid_clock_and_is_idempotent(self):
        self.assertEqual(self.set_time(), 0)
        before = self.registers[:]
        self.calls.clear()
        initialized = c.c_bool(True)
        self.assertEqual(self.lib.ws_rtc_initialize(self.transfer, c.byref(initialized)), 0)
        self.assertFalse(initialized.value)
        self.assertEqual(self.registers, before)
        self.assertEqual(self.calls, [(0x51, b'\x00', 11)])

    def test_startup_never_writes_after_read_failure(self):
        self.fail_call = 1
        initialized = c.c_bool(True)
        self.assertNotEqual(self.lib.ws_rtc_initialize(self.transfer, c.byref(initialized)), 0)
        self.assertFalse(initialized.value)
        self.assertEqual(self.calls, [(0x51, b'\x00', 11)])
