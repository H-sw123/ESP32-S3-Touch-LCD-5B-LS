"""Run the production GT911 configuration transaction against a simulated device."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
COMPONENT = ROOT / 'examples/esp-idf/components/waveshare_esp_boards'
Read = c.CFUNCTYPE(c.c_int, c.c_void_p, c.c_uint16, c.POINTER(c.c_uint8), c.c_size_t)
Write = c.CFUNCTYPE(c.c_int, c.c_void_p, c.c_uint16, c.POINTER(c.c_uint8), c.c_size_t)
Delay = c.CFUNCTYPE(None, c.c_uint32)
Print = c.CFUNCTYPE(None, c.c_void_p, c.c_char_p)


class IO(c.Structure):
    _fields_ = [('context', c.c_void_p), ('read', Read), ('write', Write), ('delay_ms', Delay)]


class Status(c.Structure):
    _fields_ = [(name, c.c_uint16) for name in ('before_width', 'before_height', 'width', 'height', 'firmware')]
    _fields_ += [('version', c.c_uint8), ('changed', c.c_bool)]


class TouchConfigTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        library = str(pathlib.Path(cls.tmp.name) / 'touch.so')
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common/tests/host_stubs'), '-I' + str(COMPONENT / 'include'),
                        str(COMPONENT / 'waveshare_touch_config.c'), '-o', library],
                       check=True, capture_output=True, text=True)
        cls.lib = c.CDLL(library)
        cls.lib.ws_touch_configure.argtypes = [c.POINTER(IO), c.c_bool, c.POINTER(Status)]
        cls.lib.ws_touch_dump.argtypes = [c.POINTER(IO), Print, c.c_void_p]
        cls.lib.ws_touch_startup.argtypes = [c.POINTER(IO), Print, c.c_void_p]
        cls.lib.ws_touch_map_prepare.argtypes = [c.POINTER(IO)]
        cls.lib.ws_touch_map_point.argtypes = [c.POINTER(c.c_uint16), c.POINTER(c.c_uint16)]

    def setUp(self):
        self.lib.ws_touch_map_invalidate()
        self.config = bytearray((n * 7 + 3) % 256 for n in range(186))
        self.config[1:5] = bytes.fromhex('20 03 e0 01')
        self.config[184] = (-sum(self.config[:184])) & 255
        self.config[185] = 0
        self.product = b'911\0\x34\x12'
        self.writes = []
        self.fail_reg = None
        self.read_fail = self.write_fail = self.ignore_write = self.stuck = self.corrupt = False
        self.read_cb, self.write_cb, self.delay_cb = Read(self.read), Write(self.write), Delay(self.delay)
        self.io = IO(None, self.read_cb, self.write_cb, self.delay_cb)

    def read(self, context, reg, data, length):
        if self.read_fail or reg == self.fail_reg:
            return -1
        source = self.product if reg == 0x8140 else self.config if reg == 0x8047 else b''
        if len(source) != length:
            return -1
        for n, value in enumerate(source):
            data[n] = value
        return 0

    def write(self, context, reg, data, length):
        self.writes.append((reg, bytes(data[:length])))
        if self.write_fail:
            return -1
        if not self.ignore_write:
            self.config[:] = data[:length]
        return 0

    def delay(self, ms):
        if not self.stuck:
            self.config[185] = 0
        if self.corrupt:
            self.config[8] ^= 1
            self.config[184] = (-sum(self.config[:184])) & 255

    def configure(self, apply=True):
        status = Status()
        ret = self.lib.ws_touch_configure(c.byref(self.io), apply, c.byref(status))
        return ret, status

    def test_conversion_preserves_panel_profile_and_recomputes_checksum(self):
        original = self.config[:]
        ret, status = self.configure()
        self.assertEqual(ret, 0)
        self.assertTrue(status.changed)
        self.assertEqual((status.before_width, status.before_height, status.width, status.height), (800, 480, 1024, 600))
        self.assertEqual(status.firmware, 0x1234)
        self.assertEqual(status.version, 0x5B)
        # Preserve the user's explicit manual-write version setting.
        self.assertEqual(self.config[0], 0x5B)
        self.assertEqual(self.config[5:184], original[5:184])
        self.assertEqual(self.config[1:5], bytes.fromhex('00 04 58 02'))
        self.assertEqual(sum(self.config[:185]) & 255, 0)
        self.assertEqual(self.writes[0][0], 0x8047)
        self.assertEqual(len(self.writes[0][1]), 186)
        self.assertEqual(self.writes[0][1][185], 1)

    def test_read_only_and_already_matching_never_write(self):
        ret, status = self.configure(False)
        self.assertEqual(ret, 0)
        self.assertFalse(status.changed)
        self.assertEqual(self.writes, [])
        self.assertEqual(self.configure()[0], 0)
        self.writes.clear()
        ret, status = self.configure()
        self.assertEqual(ret, 0)
        self.assertFalse(status.changed)
        self.assertEqual(self.writes, [])

    def dump(self):
        lines = []
        emit = Print(lambda context, line: lines.append(line.decode()))
        # The snapshot must work without write or delay callbacks.
        read_only = IO(None, self.read_cb, Write(), Delay())
        ret = self.lib.ws_touch_dump(c.byref(read_only), emit, None)
        return ret, lines

    def test_dump_prints_all_186_bytes_with_register_addresses(self):
        before = self.config[:]
        ret, lines = self.dump()
        self.assertEqual(ret, 0)
        dumped = bytearray()
        for line in lines:
            if line.startswith('0x'):
                address, data = line.split(':', 1)
                if int(address, 16) == 0x8140:
                    self.assertEqual(bytes.fromhex(data), self.product)
                else:
                    self.assertEqual(int(address, 16), 0x8047 + len(dumped))
                    dumped.extend(bytes.fromhex(data))
        self.assertEqual(dumped, before)
        text = '\n'.join(lines)
        self.assertIn('firmware=0x1234', text)
        self.assertIn('Config version=0x03', text)
        self.assertIn('resolution=800x480', text)
        self.assertIn('(OK)', text)
        self.assertEqual(self.config, before)
        self.assertEqual(self.writes, [])

    def test_dump_keeps_corrupt_checksum_bytes_visible_without_writing(self):
        self.config[184] ^= 1
        before = self.config[:]
        ret, lines = self.dump()
        self.assertNotEqual(ret, 0)
        self.assertIn('(BAD)', '\n'.join(lines))
        self.assertTrue(any(line.startswith('0x80F7:') for line in lines))
        self.assertEqual(self.config, before)
        self.assertEqual(self.writes, [])

    def test_dump_reports_fresh_as_unsettled_without_clearing_it(self):
        self.config[185] = 1
        ret, lines = self.dump()
        self.assertNotEqual(ret, 0)
        self.assertIn('Fresh=0x01', '\n'.join(lines))
        self.assertEqual(self.config[185], 1)
        self.assertEqual(self.writes, [])

    def test_dump_bus_failure_does_not_print_fake_configuration(self):
        for reg in (0x8140, 0x8047):
            self.fail_reg = reg
            ret, lines = self.dump()
            self.assertNotEqual(ret, 0)
            self.assertFalse(any(line.startswith('0x8047:') for line in lines))
            self.assertFalse(any('Config version=' in line for line in lines))
            self.assertEqual(self.writes, [])

    def test_dump_unknown_product_skips_configuration(self):
        self.product = b'927\0\x34\x12'
        ret, lines = self.dump()
        self.assertNotEqual(ret, 0)
        self.assertIn('Unsupported product ID', '\n'.join(lines))
        self.assertFalse(any(line.startswith('0x8047:') for line in lines))
        self.assertEqual(self.writes, [])

    def test_bad_checksum_wrong_chip_unknown_resolution_refuse_writes(self):
        for fault in ('checksum', 'chip', 'resolution', 'fresh'):
            self.setUp()
            if fault == 'checksum':
                self.config[184] ^= 1
            elif fault == 'chip':
                self.product = b'927\0\x34\x12'
            elif fault == 'fresh':
                self.config[185] = 3
            else:
                self.config[1:5] = bytes.fromhex('80 07 38 04')
                self.config[184] = (-sum(self.config[:184])) & 255
            self.assertNotEqual(self.configure()[0], 0)
            self.assertEqual(self.writes, [])

    def test_bus_failures_and_ignored_or_corrupted_writes_cannot_pass(self):
        for fault in ('read_fail', 'write_fail', 'ignore_write', 'corrupt', 'stuck'):
            self.setUp()
            setattr(self, fault, True)
            ret, status = self.configure()
            self.assertNotEqual(ret, 0, fault)
            self.assertFalse(status.changed, fault)

    def test_pending_configuration_times_out_without_writing(self):
        self.config[185] = 1
        self.stuck = True
        self.assertNotEqual(self.configure()[0], 0)
        self.assertEqual(self.writes, [])

    def map_point(self, x, y):
        x, y = c.c_uint16(x), c.c_uint16(y)
        ret = self.lib.ws_touch_map_point(c.byref(x), c.byref(y))
        return ret, x.value, y.value

    def startup(self):
        lines = []
        emit = Print(lambda context, line: lines.append((line.decode(), len(self.writes))))
        ret = self.lib.ws_touch_startup(c.byref(self.io), emit, None)
        return ret, lines

    def test_startup_dumps_original_then_converts_once_and_skips_next_boot(self):
        ret, lines = self.startup()
        self.assertEqual(ret, 0)
        snapshot = [(line, writes) for line, writes in lines if line.startswith('0x80')]
        self.assertEqual(len(snapshot), 12)
        self.assertTrue(all(writes == 0 for _, writes in snapshot))
        self.assertIn('20 03 E0 01', snapshot[0][0])
        self.assertEqual(len(self.writes), 1)
        self.assertEqual(self.config[1:5], bytes.fromhex('00 04 58 02'))
        self.assertIn('config=0x5B', lines[-1][0])
        self.assertIn('full readback matched', lines[-1][0])
        self.assertEqual(self.map_point(400, 240), (0, 400, 240))
        self.lib.ws_touch_map_invalidate()
        ret, lines = self.startup()
        self.assertEqual(ret, 0)
        self.assertIn('already 1024x600', lines[-1][0])
        self.assertEqual(len(self.writes), 1)

    def test_startup_native_profile_preserves_original_version(self):
        self.config[1:5] = bytes.fromhex('00 04 58 02')
        self.config[184] = (-sum(self.config[:184])) & 255
        original = self.config[:]
        self.assertEqual(self.startup()[0], 0)
        self.assertEqual(self.config, original)
        self.assertEqual(self.writes, [])

    def test_startup_invalid_or_unknown_profile_never_writes(self):
        for fault in ('read_fail', 'checksum', 'fresh', 'product', 'resolution'):
            self.setUp()
            if fault == 'read_fail':
                self.read_fail = True
            elif fault == 'checksum':
                self.config[184] ^= 1
            elif fault == 'fresh':
                self.config[185] = 1
            elif fault == 'product':
                self.product = b'927\0\x34\x12'
            else:
                self.config[1:5] = bytes.fromhex('80 07 38 04')
                self.config[184] = (-sum(self.config[:184])) & 255
            ret, lines = self.startup()
            self.assertNotEqual(ret, 0, fault)
            self.assertIn('update NOT verified', lines[-1][0])
            self.assertEqual(self.writes, [])

    def test_startup_write_and_readback_failures_do_not_retry_or_claim_success(self):
        for fault in ('write_fail', 'ignore_write', 'corrupt', 'stuck'):
            self.setUp()
            setattr(self, fault, True)
            ret, lines = self.startup()
            self.assertNotEqual(ret, 0, fault)
            self.assertEqual(len(self.writes), 1, fault)
            self.assertIn('configuration update/readback failed', lines[-1][0])
            self.assertIn('no automatic retry', lines[-1][0])

    def test_800_profile_maps_corners_and_bottom_tools_without_writes(self):
        self.assertEqual(self.dump()[0], 0)
        self.assertEqual(self.map_point(0, 0), (0, 0, 0))
        self.assertEqual(self.map_point(799, 479), (0, 1023, 599))
        self.assertEqual(self.map_point(400, 240), (0, 512, 300))
        # Touch at the displayed Tools button centre (306, 548).
        ret, x, y = self.map_point(239, 438)
        self.assertEqual(ret, 0)
        self.assertTrue(216 <= x < 396 and 527 <= y < 569)
        # The same mapping also reaches the manual write button.
        ret, x, y = self.map_point(391, 352)
        self.assertEqual(ret, 0)
        self.assertTrue(396 <= x < 606 and 416 <= y < 464)
        self.assertEqual(self.writes, [])

    def test_manual_conversion_switches_to_native_coordinates(self):
        self.assertEqual(self.configure(False)[0], 0)
        self.assertEqual(self.map_point(400, 240), (0, 512, 300))
        self.assertEqual(self.configure(True)[0], 0)
        self.assertEqual(self.map_point(400, 240), (0, 400, 240))
        self.assertEqual(self.map_point(1023, 599), (0, 1023, 599))

    def test_coordinates_clamp_at_display_edges(self):
        self.assertEqual(self.configure(False)[0], 0)
        self.assertEqual(self.map_point(800, 480), (0, 1023, 599))
        self.assertEqual(self.map_point(65535, 65535), (0, 1023, 599))
        self.assertEqual(self.configure(True)[0], 0)
        self.assertEqual(self.map_point(1024, 600), (0, 1023, 599))

    def test_invalid_snapshot_never_chooses_a_coordinate_range(self):
        for fault in ('checksum', 'fresh', 'resolution', 'read'):
            self.setUp()
            self.assertEqual(self.dump()[0], 0)
            if fault == 'checksum':
                self.config[184] ^= 1
            elif fault == 'fresh':
                self.config[185] = 1
            elif fault == 'read':
                self.read_fail = True
            else:
                self.config[1:5] = bytes.fromhex('80 07 38 04')
                self.config[184] = (-sum(self.config[:184])) & 255
            self.dump()
            self.assertNotEqual(self.map_point(400, 240)[0], 0, fault)
            self.assertEqual(self.writes, [])

    def test_uncertain_write_requires_read_before_resuming_input(self):
        self.assertEqual(self.configure(False)[0], 0)
        self.write_fail = True
        self.assertNotEqual(self.configure(True)[0], 0)
        self.assertNotEqual(self.map_point(400, 240)[0], 0)
        # A failed transaction could nevertheless have changed the controller.
        self.config[:] = self.writes[-1][1]
        self.config[185] = 0
        self.read_fail = True
        self.assertNotEqual(self.lib.ws_touch_map_prepare(c.byref(self.io)), 0)
        self.assertNotEqual(self.map_point(400, 240)[0], 0)
        self.read_fail = False
        self.assertEqual(self.lib.ws_touch_map_prepare(c.byref(self.io)), 0)
        self.assertEqual(self.map_point(400, 240), (0, 400, 240))
        self.assertEqual(len(self.writes), 1)

    def test_rejected_write_keeps_verified_old_coordinate_range(self):
        self.ignore_write = True
        self.assertNotEqual(self.configure(True)[0], 0)
        self.assertEqual(self.map_point(400, 240), (0, 512, 300))

    def test_after_reset_read_only_probe_reloads_original_range(self):
        original = self.config[:]
        self.assertEqual(self.configure(True)[0], 0)
        self.config[:] = original  # Emulate nonpersistent configuration on reset.
        self.lib.ws_touch_map_invalidate()
        self.assertNotEqual(self.map_point(400, 240)[0], 0)
        read_only = IO(None, self.read_cb, Write(), self.delay_cb)
        self.assertEqual(self.lib.ws_touch_map_prepare(c.byref(read_only)), 0)
        self.assertEqual(self.map_point(400, 240), (0, 512, 300))
        self.assertEqual(len(self.writes), 1)
