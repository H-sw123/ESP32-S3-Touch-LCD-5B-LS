"""Check the real LVGL configuration through ordinary Arduino library include paths."""
import pathlib
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
LIBRARIES = ROOT / 'examples/arduino/libraries'


class ArduinoConfigurationTests(unittest.TestCase):
    def test_upstream_lvgl_loads_product_config_without_defines(self):
        result = subprocess.run([
            'cc', '-E', '-dM', '-x', 'c',
            '-I' + str(LIBRARIES / 'board_config/src'),
            '-I' + str(LIBRARIES / 'lvgl/src'),
            '-include', 'lvgl.h', '-'], input='', capture_output=True, text=True, check=True)
        macros = result.stdout.splitlines()
        for definition in ('LVGL_VERSION_MAJOR 9', 'LVGL_VERSION_MINOR 6',
                           'LV_COLOR_DEPTH 16', 'LV_USE_OS LV_OS_NONE',
                           'LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB',
                           'LV_BUILD_EXAMPLES 0', 'LV_USE_DEMO_WIDGETS 0'):
            with self.subTest(definition=definition):
                self.assertIn('#define ' + definition, macros)
