"""Run the production I2C diagnostic with a register-aware simulated bus."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
COMPONENT = ROOT / 'examples/esp-idf/components/waveshare_esp_boards'


class I2cDiagnosticTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        source = (ROOT / 'examples/common/board_tests.c').read_text()
        # Compile the actual function body, excluding unrelated RTOS/network drivers.
        start = source.index('static void i2c_test(void)\n{')
        end = source.index('\nstatic bool rtc_read_valid', start)
        diagnostic = source[start:end]
        harness = r'''
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "esp_err.h"
#include "waveshare_hw.h"
#include "waveshare_glue.h"
enum { WS_I2C, WS_PASS, WS_FAIL };
static uint8_t product[4];
static int fault, verdict;
static char message[192];
static esp_err_t i2c_transfer(uint8_t addr, const uint8_t *tx, size_t tx_n,
                              uint8_t *rx, size_t rx_n)
{
    memset(rx, 0, rx_n);
    if (addr == WS_RTC_ADDRESS && tx_n == 1 && tx[0] == 0 && rx_n == 1)
        return fault == 1 ? ESP_FAIL : ESP_OK;
    if (addr == WS_TOUCH_ADDRESS && tx_n == 2 && rx_n == 4) {
        if (fault == 2) return ESP_FAIL;
        /* Wrong registers can ACK successfully but return unrelated bytes. */
        unsigned reg = ((unsigned)tx[0] << 8) | tx[1];
        if (reg == 0x8140) memcpy(rx, product, 4);
        return ESP_OK;
    }
    return ESP_FAIL;
}
static esp_err_t ws_expander_check(void) { return fault == 3 ? ESP_FAIL : ESP_OK; }
static const char *esp_err_to_name(esp_err_t err) { return err ? "ESP_FAIL" : "ESP_OK"; }
static void set_status(int id, int status) { (void)id; verdict = status; }
static void report(int id, const char *format, ...)
{
    (void)id;
    va_list ap;
    va_start(ap, format);
    vsnprintf(message, sizeof(message), format, ap);
    va_end(ap);
}
'''
        harness += diagnostic
        harness += r'''
bool run(const uint8_t *id, int fail)
{
    memcpy(product, id, 4);
    fault = fail;
    verdict = WS_FAIL;
    i2c_test();
    return verdict == WS_PASS;
}
const char *result(void) { return message; }
'''
        file = pathlib.Path(cls.tmp.name) / 'diagnostic.c'
        file.write_text(harness)
        library = pathlib.Path(cls.tmp.name) / 'diagnostic.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common/tests/host_stubs'), '-I' + str(COMPONENT / 'include'),
                        str(file), '-o', str(library)], check=True)
        cls.lib = c.CDLL(str(library))
        cls.lib.run.argtypes = [c.c_char_p, c.c_int]
        cls.lib.run.restype = c.c_bool
        cls.lib.result.restype = c.c_char_p

    def test_reads_correct_register_in_wire_order(self):
        for product in (b'911\0', b'9110'):
            self.assertTrue(self.lib.run(product, 0))
            text = self.lib.result().decode()
            self.assertIn('GT911 read: ESP_OK | ID MATCH', text)
            self.assertIn('39 31 31 ' + ('00' if product[3] == 0 else '30'), text)

    def test_ack_with_wrong_id_is_explicit_mismatch(self):
        for product in (b'\0\0\0\0', b'927\0', b'911X', b'\xff\xff\xff\xff'):
            self.assertFalse(self.lib.run(product, 0))
            self.assertIn(b'GT911 read: ESP_OK | ID MISMATCH', self.lib.result())

    def test_any_device_failure_prevents_pass(self):
        for fault, text in ((1, b'RTC: ESP_FAIL'), (2, b'GT911 read: ESP_FAIL | ID NOT READ'),
                            (3, b'CH422G: ESP_FAIL')):
            self.assertFalse(self.lib.run(b'911\0', fault))
            self.assertIn(text, self.lib.result())
