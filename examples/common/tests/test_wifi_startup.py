"""Exercise production Wi-Fi preparation and scan with driver fault injection."""
import ctypes as c
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]


class WifiStartupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        source = (ROOT / 'examples/common/board_tests.c').read_text()
        start = source.index('static esp_err_t wifi_initialize(void)\n{')
        end = source.index('\nstatic void run_command(', start)
        harness = r'''
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
enum { WS_WIFI, WS_PASS = 1, WS_FAIL = 2 };
typedef int esp_netif_t;
typedef struct { int unused; } wifi_init_config_t;
typedef struct {
    bool show_hidden; int scan_type;
    struct { struct { int min, max; } active; } scan_time;
} wifi_scan_config_t;
typedef struct { char ssid[33]; int rssi; } wifi_ap_record_t;
#define WIFI_INIT_CONFIG_DEFAULT() ((wifi_init_config_t){0})
#define WIFI_STORAGE_RAM 0
#define WIFI_MODE_STA 1
#define WIFI_SCAN_TYPE_ACTIVE 0
static bool wifi_ready;
static esp_err_t network_error, wifi_startup_error;
static int fault, verdict, netif, inits, starts, stops, scans, deinitializes, destroys;
static uint16_t found;
static bool running;
static esp_netif_t *esp_netif_create_default_wifi_sta(void)
{ return fault == 1 ? NULL : &netif; }
static esp_err_t esp_wifi_init(const wifi_init_config_t *cfg)
{ (void)cfg; ++inits; return fault == 2 ? ESP_FAIL : ESP_OK; }
static esp_err_t esp_wifi_set_storage(int storage)
{ (void)storage; return fault == 3 ? ESP_FAIL : ESP_OK; }
static esp_err_t esp_wifi_set_mode(int mode)
{ (void)mode; return fault == 4 ? ESP_FAIL : ESP_OK; }
static esp_err_t esp_wifi_deinit(void) { ++deinitializes; return ESP_OK; }
static void esp_netif_destroy_default_wifi(esp_netif_t *sta) { (void)sta; ++destroys; }
static esp_err_t esp_wifi_start(void)
{ ++starts; if (fault == 5) return ESP_FAIL; running = true; return ESP_OK; }
static esp_err_t esp_wifi_stop(void)
{ ++stops; if (fault == 6) return ESP_FAIL; running = false; return ESP_OK; }
static esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *cfg, bool block)
{ (void)cfg; (void)block; ++scans; return fault == 7 ? ESP_FAIL : ESP_OK; }
static esp_err_t esp_wifi_scan_get_ap_num(uint16_t *total) { *total = found; return ESP_OK; }
static esp_err_t esp_wifi_scan_get_ap_records(uint16_t *count, wifi_ap_record_t *ap)
{ *count = found ? 1 : 0; strcpy(ap->ssid, "test"); ap->rssi = -42; return ESP_OK; }
static esp_err_t esp_wifi_clear_ap_list(void) { return ESP_OK; }
static void report(int id, const char *format, ...) { (void)id; (void)format; }
static void report_error(int id, const char *action, esp_err_t error)
{ (void)id; (void)action; (void)error; verdict = WS_FAIL; }
static void set_status(int id, int status) { (void)id; verdict = status; }
'''
        harness += source[start:end]
        harness += r'''
int prepare(int failure)
{
    wifi_ready = running = false;
    inits = starts = stops = scans = deinitializes = destroys = verdict = 0;
    fault = failure;
    network_error = failure == 8 ? ESP_FAIL : ESP_OK;
    wifi_startup_error = wifi_prepare_before_display();
    return wifi_startup_error;
}
int scan(int failure, int ap_count)
{ fault = failure; found = ap_count; wifi_test(); return verdict; }
int value(int key)
{
    switch (key) {
        case 0: return inits; case 1: return starts; case 2: return stops;
        case 3: return scans; case 4: return running; case 5: return verdict;
        case 6: return deinitializes; case 7: return destroys;
    }
    return -1;
}
'''
        file = pathlib.Path(cls.tmp.name) / 'wifi.c'
        file.write_text(harness)
        library = pathlib.Path(cls.tmp.name) / 'wifi.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ROOT / 'examples/common/tests/host_stubs'), str(file), '-o', str(library)], check=True)
        cls.lib = c.CDLL(str(library))
        cls.lib.prepare.argtypes = [c.c_int]
        cls.lib.scan.argtypes = [c.c_int, c.c_int]
        cls.lib.value.argtypes = [c.c_int]

    def test_preparation_stops_radio_without_claiming_scan_pass(self):
        self.assertEqual(self.lib.prepare(0), 0)
        self.assertEqual([self.lib.value(i) for i in range(6)], [1, 1, 1, 0, 0, 0])

    def test_scan_reuses_prepared_driver_and_retests(self):
        self.lib.prepare(0)
        self.assertEqual(self.lib.scan(0, 3), 1)
        self.assertEqual(self.lib.scan(0, 2), 1)
        self.assertEqual([self.lib.value(i) for i in range(5)], [1, 3, 3, 2, 0])

    def test_preparation_errors_prevent_retries_during_display(self):
        for failure in range(1, 9):
            if failure == 7:  # Scan is deliberately not performed during preparation.
                continue
            with self.subTest(failure=failure):
                self.assertNotEqual(self.lib.prepare(failure), 0)
                before = [self.lib.value(i) for i in range(4)]
                self.assertEqual(self.lib.scan(0, 3), 2)
                self.assertEqual([self.lib.value(i) for i in range(4)], before)

    def test_partial_initialization_cleans_up(self):
        for failure in (3, 4):
            self.lib.prepare(failure)
            self.assertEqual(self.lib.value(6), 1)
            self.assertEqual(self.lib.value(7), 1)

    def test_no_access_points_is_not_pass(self):
        self.lib.prepare(0)
        self.assertEqual(self.lib.scan(0, 0), 2)

    def test_scan_failure_stops_radio(self):
        self.lib.prepare(0)
        self.assertEqual(self.lib.scan(7, 3), 2)
        self.assertEqual(self.lib.value(4), 0)


if __name__ == '__main__':
    unittest.main()
