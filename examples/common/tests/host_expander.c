#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/semphr.h"
#include "waveshare_expander.h"
#include "waveshare_glue.h"
#include "waveshare_hw.h"
#include "waveshare_touch_recovery.h"
#include "driver/gpio.h"

static uint8_t physical, config;
static unsigned writes;
static bool fail_read, fail_write, fail_after_write, stuck_low, check_keep_high;
static bool reset_test, bad_id, force_driver_failure;
static int int_mode = GPIO_MODE_INPUT, int_level = 1;
static int64_t now_us, reset_low_at, address_low_at;
static unsigned driver_reads, transfers, touch_resets;
static uint8_t touch_address = WS_TOUCH_ADDRESS;
int64_t esp_timer_get_time(void) { return now_us; }
void vTaskDelay(unsigned ticks) { now_us += (int64_t)ticks * 1000; }
int gpio_get_level(int pin) { (void)pin; return 1; }
esp_err_t gpio_set_level(int pin, int level)
{
    assert(pin == WS_TOUCH_INT);
    int_level = level;
    return ESP_OK;
}
esp_err_t gpio_set_direction(int pin, int mode)
{
    assert(pin == WS_TOUCH_INT);
    if (mode == GPIO_MODE_OUTPUT) {
        assert(!(physical & (1U << WS_EX_TOUCH_RESET)));
        assert(now_us - reset_low_at >= 20000 && int_level == 0);
        address_low_at = now_us;
    }
    int_mode = mode;
    return ESP_OK;
}
SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    SemaphoreHandle_t lock = malloc(sizeof(*lock));
    assert(lock && pthread_mutex_init(lock, NULL) == 0);
    return lock;
}
int xSemaphoreTake(SemaphoreHandle_t lock, unsigned timeout)
{
    (void)timeout;
    return pthread_mutex_lock(lock) == 0;
}
int xSemaphoreGive(SemaphoreHandle_t lock) { return pthread_mutex_unlock(lock) == 0; }
static esp_err_t transfer(uint8_t addr, const uint8_t *tx, size_t tx_n, uint8_t *rx, size_t rx_n)
{
    ++transfers;
    if (addr == WS_TOUCH_ADDRESS || addr == 0x14) {
        assert(tx_n == 2 && tx[0] == 0x81 && tx[1] == 0x40 && rx_n == 4);
        if (fail_read || addr != touch_address) return ESP_FAIL;
        memcpy(rx, bad_id ? "927" : "911", 4);
        return ESP_OK;
    }
    if (addr == WS_CH422_INPUT_ADDR) {
        assert(!tx && tx_n == 0 && rx && rx_n == 1);
        if (fail_read) return ESP_FAIL;
        *rx = stuck_low ? physical & ~(1U << WS_EX_BACKLIGHT) : physical;
        return ESP_OK;
    }
    assert(tx && tx_n == 1 && !rx && rx_n == 0);
    assert(addr == WS_CH422_OUTPUT_ADDR || addr == WS_CH422_CONFIG_ADDR);
    if (fail_write) return ESP_FAIL;
    if (addr == WS_CH422_CONFIG_ADDR) config = *tx;
    else {
        if (check_keep_high) assert((*tx & 0x0e) == 0x0e); /* Backlight, LCD, touch. */
        if (reset_test) {
            assert((*tx & (uint8_t)~(1U << WS_EX_TOUCH_RESET)) ==
                   (physical & (uint8_t)~(1U << WS_EX_TOUCH_RESET)));
            if (!(*tx & (1U << WS_EX_TOUCH_RESET))) {
                reset_low_at = now_us;
                ++touch_resets;
            } else if (!(physical & (1U << WS_EX_TOUCH_RESET)) && !fail_after_write) {
                assert(int_mode == GPIO_MODE_OUTPUT && int_level == 0);
                assert(now_us - address_low_at >= 10000);
                touch_address = WS_TOUCH_ADDRESS;
            }
        }
        physical = *tx;
    }
    ++writes;
    return fail_after_write ? ESP_FAIL : ESP_OK;
}
static esp_err_t read_touch(void *context)
{
    (void)context;
    ++driver_reads;
    return fail_read || force_driver_failure || touch_address != WS_TOUCH_ADDRESS ? ESP_FAIL : ESP_OK;
}
static void fail_three(ws_touch_guard_t *guard)
{
    for (unsigned n = 0; n < 3; ++n) assert(ws_touch_guard_read(guard, read_touch, NULL) != ESP_OK);
    assert(guard->failures == 3 && guard->attempts == 0);
}
static void start(void)
{
    assert(ws_expander_init(transfer) == ESP_OK);
    assert(config == 1 && physical == 0x10);
    assert(ws_expander_update(0x0a, 0x0a) == ESP_OK);
    assert(physical == 0x1a);
    assert(ws_expander_set_pin(WS_EX_BACKLIGHT, true) == ESP_OK);
    assert(physical == 0x1e);
    check_keep_high = true;
}
static void *toggle(void *arg)
{
    unsigned pin = (uintptr_t)arg;
    for (unsigned n = 0; n < 1000; ++n) {
        assert(ws_expander_set_pin(pin, false) == ESP_OK);
        assert(ws_expander_set_pin(pin, true) == ESP_OK);
    }
    return NULL;
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    if (!strcmp(argv[1], "startup_failure")) {
        assert(ws_expander_set_pin(WS_EX_BACKLIGHT, true) == ESP_ERR_INVALID_STATE);
        fail_write = true;
        assert(ws_expander_init(transfer) == ESP_FAIL);
        assert(ws_expander_check() == ESP_ERR_INVALID_STATE);
        fail_write = false;
        start();
    } else {
        start();
        if (!strncmp(argv[1], "prepare_", 8)) {
            assert(ws_touch_prepare(NULL) == ESP_ERR_INVALID_ARG);
            assert(ws_expander_set_pin(WS_EX_ETH_RESET, true) == ESP_OK);
            assert(ws_expander_set_pin(WS_EX_SD_CS, false) == ESP_OK);
            check_keep_high = false;
            reset_test = true;
            if (strcmp(argv[1], "prepare_healthy")) touch_address = 0x14;
            fail_read = !strcmp(argv[1], "prepare_disconnected");
            fail_write = fail_read;
            bad_id = !strcmp(argv[1], "prepare_bad_id");
            esp_err_t ret = ws_touch_prepare(transfer);
            assert(driver_reads == 0 && physical == 0x4e);
            assert(int_mode == GPIO_MODE_INPUT);
            if (!strcmp(argv[1], "prepare_healthy")) {
                assert(ret == ESP_OK && touch_resets == 0);
            } else if (!strcmp(argv[1], "prepare_address")) {
                assert(ret == ESP_OK && touch_resets == 1 && touch_address == WS_TOUCH_ADDRESS);
            } else {
                assert(ret != ESP_OK && touch_resets <= 1);
            }
            puts("PASS");
            return 0;
        }
        if (!strncmp(argv[1], "guard_", 6)) {
            ws_touch_guard_t guard = {.transfer = transfer};
            check_keep_high = false;
            reset_test = true;
            if (!strcmp(argv[1], "guard_transient")) {
                for (unsigned n = 0; n < 100; ++n) {
                    force_driver_failure = true;
                    assert(ws_touch_guard_read(&guard, read_touch, NULL) != ESP_OK);
                    force_driver_failure = false;
                    assert(ws_touch_guard_read(&guard, read_touch, NULL) == ESP_OK);
                }
                assert(touch_resets == 0 && guard.attempts == 0 && guard.failures == 0);
            } else {
                touch_address = 0x14;
                fail_read = !strcmp(argv[1], "guard_disconnected");
                fail_write = fail_read;
                bad_id = !strcmp(argv[1], "guard_bad_id");
                force_driver_failure = !strcmp(argv[1], "guard_read_failure");
                fail_three(&guard);
                esp_err_t ret = ws_touch_guard_read(&guard, read_touch, NULL);
                assert(guard.attempts == 1 && int_mode == GPIO_MODE_INPUT);
                if (!strcmp(argv[1], "guard_address")) {
                    assert(ret == ESP_OK && guard.failures == 0 && driver_reads == 4);
                    assert(touch_resets == 1 && physical == 0x1e);
                    assert(ws_touch_guard_read(&guard, read_touch, NULL) == ESP_OK);
                    assert(touch_resets == 1);
                } else {
                    assert(ret != ESP_OK && guard.failures == 3);
                    assert(driver_reads == (force_driver_failure ? 4U : 3U));
                    unsigned before = transfers, reads = driver_reads;
                    for (unsigned n = 0; n < 150; ++n) {
                        now_us += 33000;
                        assert(ws_touch_guard_read(&guard, read_touch, NULL) != ESP_OK);
                    }
                    assert(transfers == before && driver_reads == reads && guard.attempts == 1);
                    now_us += 50000;
                    assert(ws_touch_guard_read(&guard, read_touch, NULL) != ESP_OK);
                    assert(guard.attempts == 2);
                }
            }
            puts("PASS");
            return 0;
        }
        if (!strcmp(argv[1], "preserve")) {
            assert(ws_expander_set_pin(WS_EX_ETH_RESET, true) == ESP_OK && physical == 0x5e);
            assert(ws_expander_set_pin(WS_EX_SD_CS, false) == ESP_OK && physical == 0x4e);
            assert(ws_expander_set_pin(WS_EX_ETH_RESET, false) == ESP_OK && physical == 0x0e);
            assert(ws_expander_set_pin(WS_EX_SD_CS, true) == ESP_OK && physical == 0x1e);
            unsigned before = writes;
            assert(ws_expander_check() == ESP_OK && writes == before); /* Healthy: no rewriting. */
        } else if (!strcmp(argv[1], "invalid_and_reinit")) {
            unsigned before = writes;
            assert(ws_expander_init(transfer) == ESP_ERR_INVALID_STATE);
            assert(ws_expander_set_pin(8, true) == ESP_ERR_INVALID_ARG);
            assert(ws_expander_set_pin(0, true) == ESP_ERR_INVALID_ARG);
            assert(ws_expander_update(0, 0xff) == ESP_ERR_INVALID_ARG);
            assert(writes == before && physical == 0x1e);
        } else if (!strcmp(argv[1], "uncertain_write")) {
            fail_after_write = true;
            assert(ws_expander_set_pin(WS_EX_ETH_RESET, true) == ESP_FAIL && physical == 0x5e);
            fail_after_write = false;
            assert(ws_expander_check() == ESP_OK && physical == 0x1e);
            assert(ws_expander_set_pin(WS_EX_SD_CS, false) == ESP_OK && physical == 0x0e);
        } else if (!strcmp(argv[1], "recover")) {
            assert(ws_expander_set_pin(WS_EX_ETH_RESET, true) == ESP_OK);
            assert(ws_expander_set_pin(WS_EX_SD_CS, false) == ESP_OK);
            physical &= ~(1U << WS_EX_BACKLIGHT);
            config = 0;
            assert(ws_expander_check() == ESP_OK && physical == 0x4e && config == 1);
        } else if (!strcmp(argv[1], "io_failure")) {
            unsigned before = writes;
            fail_read = true;
            assert(ws_expander_check() == ESP_FAIL && writes == before);
            fail_read = false;
            physical &= ~(1U << WS_EX_BACKLIGHT);
            fail_write = true;
            assert(ws_expander_check() == ESP_FAIL);
            fail_write = false;
            assert(ws_expander_check() == ESP_OK && physical == 0x1e);
            stuck_low = true;
            assert(ws_expander_check() == ESP_ERR_INVALID_STATE);
        } else if (!strcmp(argv[1], "touch_reset")) {
            assert(ws_expander_set_pin(WS_EX_ETH_RESET, true) == ESP_OK);
            assert(ws_expander_set_pin(WS_EX_SD_CS, false) == ESP_OK);
            check_keep_high = false;
            reset_test = true;
            assert(ws_expander_touch_reset() == ESP_OK);
            assert(physical == 0x4e && int_mode == GPIO_MODE_INPUT && now_us >= 230000);
            uint8_t expected, actual;
            assert(ws_expander_snapshot(&expected, &actual) == ESP_OK);
            assert(expected == 0x4e && actual == expected);
        } else if (!strcmp(argv[1], "reset_failure")) {
            check_keep_high = false;
            fail_after_write = true;
            assert(ws_expander_touch_reset() != ESP_OK);
            assert(physical == 0x1e && int_mode == GPIO_MODE_INPUT);
            fail_after_write = false;
            assert(ws_expander_check() == ESP_OK);
            assert(ws_expander_touch_reset() == ESP_OK);
        } else if (!strcmp(argv[1], "concurrent")) {
            pthread_t sd, eth;
            assert(pthread_create(&sd, NULL, toggle, (void *)(uintptr_t)WS_EX_SD_CS) == 0);
            assert(pthread_create(&eth, NULL, toggle, (void *)(uintptr_t)WS_EX_ETH_RESET) == 0);
            assert(pthread_join(sd, NULL) == 0 && pthread_join(eth, NULL) == 0);
            assert(physical == 0x5e);
        } else assert(!"unknown scenario");
    }
    puts("PASS");
    return 0;
}
