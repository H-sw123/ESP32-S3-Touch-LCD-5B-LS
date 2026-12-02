"""Exercise the production C state owner with a simulated CH422G and real mutexes."""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
COMPONENT = ROOT / 'examples/esp-idf/components/waveshare_esp_boards'

class ExpanderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.executable = str(pathlib.Path(cls.tmp.name) / 'expander_test')
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-pthread',
                        '-I' + str(ROOT / 'examples/common/tests/host_stubs'), '-I' + str(COMPONENT / 'include'),
                        str(ROOT / 'examples/common/tests/host_expander.c'), str(COMPONENT / 'waveshare_expander.c'),
                        str(COMPONENT / 'waveshare_touch_recovery.c'),
                        '-o', cls.executable], check=True, capture_output=True, text=True)

    def run_scenario(self, name):
        result = subprocess.run([self.executable, name], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_sd_and_ethernet_preserve_backlight(self):
        self.run_scenario('preserve')
    def test_reinitialization_and_unowned_pins_rejected(self):
        self.run_scenario('invalid_and_reinit')
    def test_uncertain_write_restores_last_accepted_state(self):
        self.run_scenario('uncertain_write')
    def test_backlight_recovery_preserves_selected_sd_and_eth_reset(self):
        self.run_scenario('recover')
    def test_bus_failures_and_stuck_pin_are_reported(self):
        self.run_scenario('io_failure')
    def test_concurrent_updates_preserve_every_other_pin(self):
        self.run_scenario('concurrent')
    def test_failed_initialization_is_retryable(self):
        self.run_scenario('startup_failure')
    def test_touch_reset_preserves_selected_sd_and_backlight_and_eth(self):
        self.run_scenario('touch_reset')
    def test_failed_reset_releases_int_and_keeps_shadow(self):
        self.run_scenario('reset_failure')
    def test_touch_guard_healthy_and_transient_error_never_reset(self):
        self.run_scenario('guard_transient')
    def test_touch_guard_recovers_changed_address_and_resumes_reads(self):
        self.run_scenario('guard_address')
    def test_touch_guard_disconnected_bus_has_bounded_retries(self):
        self.run_scenario('guard_disconnected')
    def test_touch_guard_rejects_wrong_identity_after_reset(self):
        self.run_scenario('guard_bad_id')
    def test_touch_guard_requires_real_read_after_reset(self):
        self.run_scenario('guard_read_failure')
    def test_touch_startup_healthy_does_not_reset(self):
        self.run_scenario('prepare_healthy')
    def test_touch_startup_recovers_address_without_driver_handle(self):
        self.run_scenario('prepare_address')
    def test_touch_startup_disconnected_returns_failure_without_loop(self):
        self.run_scenario('prepare_disconnected')
    def test_touch_startup_rejects_wrong_identity_after_reset(self):
        self.run_scenario('prepare_bad_id')

if __name__ == '__main__':
    unittest.main()
