"""Run the production automatic sequence with simulated peripheral outcomes."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]


class AutomaticEthernetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        source = (ROOT / 'examples/common/board_tests.c').read_text()
        start = source.index('static void automatic_tests(void)\n{')
        end = source.index('\nstatic int echo_read(', start)
        sequence = source[start:end]
        # Use the real Ethernet entry guards; mock the network driver below them.
        start = source.index('static esp_err_t ethernet_start(void)\n{')
        end = source.index('    esp_err_t ret;', start)
        ethernet = source[start:end] + '    ++driver_starts; return ESP_OK;\n}\n'
        harness = r'''
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
#include "waveshare_hw.h"
typedef enum { WS_INFO, WS_I2C, WS_RTC, WS_SD, WS_ETH, WS_RS485, WS_CAN,
               WS_WIFI, WS_TOUCH, WS_TEST_COUNT } ws_test_id_t;
enum { WS_PENDING, WS_RUNNING, WS_PASS, WS_FAIL };
typedef struct { char line[WS_TEST_COUNT][192]; int status[WS_TEST_COUNT];
                 uint32_t round, elapsed_ms; bool automatic; } ws_snapshot_t;
typedef struct { ws_test_id_t id; bool init_rtc; } test_command_t;
typedef struct { int ip; } esp_netif_ip_info_t;
#define IPSTR "%d"
#define IP2STR(ip) (*(ip))
#define portMAX_DELAY 0
#define state_lock 0
#define xSemaphoreTake(a, b) ((void)0)
#define xSemaphoreGive(a) ((void)0)
static ws_snapshot_t state;
static int64_t auto_started;
static int ethernet_netif, driver_starts, dhcp_checks, remove_calls;
static bool sd_pass, spi_ready_for_ethernet, cleanup_fails, dhcp_pass;
static esp_err_t network_error;
static int64_t esp_timer_get_time(void) { return 1000000; }
static void set_status(int id, int status) { state.status[id] = status; }
static void report(int id, const char *format, ...)
{
    va_list ap; va_start(ap, format);
    vsnprintf(state.line[id], sizeof(state.line[id]), format, ap);
    va_end(ap);
}
static void report_error(int id, const char *message, esp_err_t error)
{ report(id, "%s: %d", message, error); set_status(id, WS_FAIL); }
static void ws_tests_snapshot(ws_snapshot_t *out) { *out = state; }
static esp_err_t ethernet_remove(void)
{ return ++remove_calls == 1 && cleanup_fails ? ESP_FAIL : ESP_OK; }
static void run_command(const test_command_t *cmd)
{
    set_status(cmd->id, cmd->id == WS_SD && !sd_pass ? WS_FAIL : WS_PASS);
    if (cmd->id == WS_RS485) set_status(WS_CAN, WS_PASS);
}
static esp_err_t rs485_set_baud(unsigned baud) { (void)baud; return ESP_OK; }
static void bridge_failed(const char *message) { (void)message; }
static esp_err_t ws_expander_check(void) { return ESP_OK; }
static void eth_test(void) { ++dhcp_checks; set_status(WS_ETH, dhcp_pass ? WS_PASS : WS_FAIL); }
static void finish_test(int id) { if (state.status[id] == WS_RUNNING) set_status(id, WS_FAIL); }
static esp_err_t esp_netif_get_ip_info(int netif, esp_netif_ip_info_t *ip)
{ (void)netif; ip->ip = 1; return ESP_OK; }
'''
        harness += ethernet + sequence
        harness += r'''
void run(bool card_ok, bool bus_released, bool cleanup_error, bool got_ip, int net_error)
{
    memset(&state, 0, sizeof(state));
    driver_starts = dhcp_checks = remove_calls = 0;
    sd_pass = card_ok; spi_ready_for_ethernet = bus_released;
    cleanup_fails = cleanup_error; dhcp_pass = got_ip; network_error = net_error;
    automatic_tests();
}
int starts(void) { return driver_starts; }
int checks(void) { return dhcp_checks; }
bool ethernet_passed(void) { return state.status[WS_ETH] == WS_PASS; }
bool sd_passed(void) { return state.status[WS_SD] == WS_PASS; }
'''
        file = pathlib.Path(cls.tmp.name) / 'automatic.c'
        file.write_text(harness)
        library = pathlib.Path(cls.tmp.name) / 'automatic.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common/tests/host_stubs'),
                        '-I' + str(ROOT / 'examples/esp-idf/components/waveshare_esp_boards/include'),
                        str(file), '-o', str(library)], check=True)
        cls.lib = c.CDLL(str(library))
        cls.lib.run.argtypes = [c.c_bool, c.c_bool, c.c_bool, c.c_bool, c.c_int]

    def test_missing_or_unreadable_sd_does_not_block_ethernet_after_release(self):
        self.lib.run(False, True, False, True, 0)
        self.assertEqual((self.lib.starts(), self.lib.checks()), (1, 1))
        self.assertTrue(self.lib.ethernet_passed())
        self.assertFalse(self.lib.sd_passed())

    def test_good_sd_still_allows_ethernet(self):
        self.lib.run(True, True, False, True, 0)
        self.assertTrue(self.lib.sd_passed())
        self.assertTrue(self.lib.ethernet_passed())

    def test_unreleased_spi_blocks_driver_even_if_sd_read_passed(self):
        for card_ok in (False, True):
            self.lib.run(card_ok, False, False, True, 0)
            self.assertEqual((self.lib.starts(), self.lib.checks()), (0, 0))
            self.assertFalse(self.lib.ethernet_passed())

    def test_previous_ethernet_cleanup_and_network_errors_block_start(self):
        for cleanup_error, net_error in ((True, 0), (False, -1)):
            self.lib.run(False, True, cleanup_error, True, net_error)
            self.assertEqual((self.lib.starts(), self.lib.checks()), (0, 0))
            self.assertFalse(self.lib.ethernet_passed())

    def test_no_card_does_not_skip_actual_dhcp_verification(self):
        self.lib.run(False, True, False, False, 0)
        self.assertEqual((self.lib.starts(), self.lib.checks()), (1, 1))
        self.assertFalse(self.lib.ethernet_passed())
