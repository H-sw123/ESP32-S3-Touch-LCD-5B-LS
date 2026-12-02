#include "board_tests.h"
#include "waveshare_hw.h"
#include "waveshare_glue.h"
#include "ethernet_speed.h"
#include "bridge_check.h"
#include "esp_random.h"
#include <errno.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <dirent.h>
#include "driver/gpio.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_mac.h"
#include "esp_eth.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#if ESP_IDF_VERSION_MAJOR >= 6
#include "esp_eth_mac_w5500.h"
#include "esp_eth_phy_w5500.h"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

static spi_host_device_t storage_spi;
static uart_port_t rs485_uart;
static ws_i2c_transfer_t i2c_transfer;
static ws_expander_pin_t set_ex_pin;
static QueueHandle_t commands;
typedef struct { ws_test_id_t id; uint32_t baud; bool set_rtc, init_rtc, program_touch, speed, automatic; ws_rtc_time_t rtc; } test_command_t;
static bool speed_cancelled;
static bool rtc_factory_default;
static ws_touch_operation_t touch_operation;
static uint32_t rs485_baud = WS_UART_BAUD;
static SemaphoreHandle_t state_lock;
static ws_snapshot_t state;
static int64_t auto_started;
static esp_eth_handle_t ethernet;
static esp_eth_mac_t *ethernet_mac;
static esp_eth_phy_t *ethernet_phy;
static esp_eth_netif_glue_handle_t ethernet_glue;
static SemaphoreHandle_t ethernet_stopped;
static bool sd_attempted;
static bool spi_ready_for_ethernet;
static void sd_test(void);
static esp_netif_t *ethernet_netif;
static bool eth_running;
static int64_t eth_started_at;
static twai_node_handle_t can_node;
static QueueHandle_t can_results, can_tx_result;
typedef struct { uint32_t id; uint8_t length, bytes[8]; bool rtr, extended; } can_result_t;
/* Driver retains the frame until TX completes; storage must outlive timeout. */
static uint8_t can_payload[WS_BRIDGE_BYTES];
static twai_frame_t can_frame = {.header.id = WS_BRIDGE_ID, .buffer = can_payload, .buffer_len = sizeof(can_payload)};
static bool wifi_ready;
static esp_err_t wifi_startup_error;
static void monitor_expander(void)
{
    /* Hardware waits must not starve the shared IO output monitor. */
    static int64_t last_check;
    int64_t now = esp_timer_get_time();
    if (now - last_check >= 1000000) {
        (void)ws_expander_check();
        last_check = now;
    }
}
static esp_err_t network_error;
static esp_event_handler_instance_t eth_events, ip_events;
static void set_status(ws_test_id_t id, ws_test_status_t status)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    state.status[id] = status;
    xSemaphoreGive(state_lock);
}
static void finish_test(ws_test_id_t id)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    if (state.status[id] == WS_RUNNING) state.status[id] = WS_FAIL;
    ESP_LOGI("ws_auto", "test=%d result=%s | %s", id,
        state.status[id] == WS_PASS ? "PASS" : "FAIL", state.line[id]);
    xSemaphoreGive(state_lock);
}

static void report(ws_test_id_t id, const char *format, ...)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    va_list ap;
    va_start(ap, format);
    vsnprintf(state.line[id], sizeof(state.line[id]), format, ap);
    va_end(ap);
    if (id == WS_RTC) ESP_LOGI("ws_rtc", "%s", state.line[id]);
    if (id == WS_I2C) ESP_LOGI("ws_i2c", "%s", state.line[id]);
    if (id == WS_TOUCH) ESP_LOGI("ws_touch_config", "%s", state.line[id]);
    if (id == WS_ETH) ESP_LOGI("ws_ethernet", "%s", state.line[id]);
    xSemaphoreGive(state_lock);
}
static void report_error(ws_test_id_t id, const char *action, esp_err_t err)
{
    report(id, "%s: %s", action, esp_err_to_name(err));
    set_status(id, WS_FAIL);
}
void ws_tests_snapshot(ws_snapshot_t *out)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    *out = state;
    if (state.automatic && auto_started) out->elapsed_ms = (esp_timer_get_time() - auto_started) / 1000;
    out->busy = state.busy || state.automatic || state.eth_speed_active || uxQueueMessagesWaiting(commands) != 0;
    xSemaphoreGive(state_lock);
}
static bool queue_idle_command(const test_command_t *command)
{
    /* Other test entry points stay present but cannot run in isolation mode. */
    if (WS_RS485_ECHO_ONLY && (command->id != WS_RS485 || !command->baud)) return false;
    xSemaphoreTake(state_lock, portMAX_DELAY);
    if (state.busy || state.automatic || state.eth_speed_active || uxQueueMessagesWaiting(commands)) {
        xSemaphoreGive(state_lock);
        return false;
    }
    /* Reserve before sending, closing the queue-pop/worker-start race. */
    state.busy = true;
    bool queued = xQueueSend(commands, command, 0) == pdTRUE;
    if (!queued) state.busy = false;
    xSemaphoreGive(state_lock);
    return queued;
}
bool ws_test_request(ws_test_id_t id)
{
    test_command_t command = {.id = id};
    return id >= 0 && id < WS_TEST_COUNT && queue_idle_command(&command);
}
bool ws_tests_auto_request(void)
{
    if (WS_RS485_ECHO_ONLY) return false;
    xSemaphoreTake(state_lock, portMAX_DELAY);
    if (state.busy || state.automatic || state.eth_speed_active || uxQueueMessagesWaiting(commands)) {
        xSemaphoreGive(state_lock);
        return false;
    }
    test_command_t command = {.automatic = true};
    state.automatic = true;
    bool queued = xQueueSend(commands, &command, 0) == pdTRUE;
    if (!queued) state.automatic = false;
    xSemaphoreGive(state_lock);
    return queued;
}
bool ws_rs485_baud_request(uint32_t baud)
{
    test_command_t command = {.id = WS_RS485, .baud = baud};
    const uint32_t rates[] = WS_RS485_BAUD_RATES;
    for (unsigned n = 0; n < sizeof(rates) / sizeof(rates[0]); ++n)
        if (baud == rates[n]) return queue_idle_command(&command);
    return false;
}
bool ws_rtc_set_request(const ws_rtc_time_t *time)
{
    if (!ws_rtc_valid(time)) return false;
    test_command_t command = {.id = WS_RTC, .set_rtc = true, .rtc = *time};
    return queue_idle_command(&command);
}
void ws_tests_set_touch_operation(ws_touch_operation_t operation)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    touch_operation = operation;
    xSemaphoreGive(state_lock);
}
bool ws_touch_program_request(void)
{
    test_command_t command = {.id = WS_TOUCH, .program_touch = true};
    return queue_idle_command(&command);
}
bool ws_eth_speed_request(void)
{
    if (WS_RS485_ECHO_ONLY) return false;
    xSemaphoreTake(state_lock, portMAX_DELAY);
    if (state.busy || state.automatic || state.eth_speed_active || uxQueueMessagesWaiting(commands)) {
        xSemaphoreGive(state_lock);
        return false;
    }
    state.eth_speed_active = true;
    speed_cancelled = false;
    test_command_t command = {.id = WS_ETH, .speed = true};
    bool queued = xQueueSend(commands, &command, 0) == pdTRUE;
    if (!queued) state.eth_speed_active = false;
    xSemaphoreGive(state_lock);
    return queued;
}
void ws_eth_speed_cancel(void)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    speed_cancelled = true;
    xSemaphoreGive(state_lock);
}
static void touch_config_test(bool apply)
{
    xSemaphoreTake(state_lock, portMAX_DELAY);
    ws_touch_operation_t operation = touch_operation;
    xSemaphoreGive(state_lock);
    if (!operation) { report(WS_TOUCH, "Touch configuration unavailable"); return; }
    report(WS_TOUCH, apply ? "Writing touch configuration; keep power connected..." : "Reading touch configuration...");
    ws_touch_config_status_t status;
    esp_err_t ret = operation(apply, &status);
    if (ret != ESP_OK) {
        report(WS_TOUCH, "Touch %s failed: %s\nRead config again; update NOT verified.", apply ? "update" : "read", esp_err_to_name(ret));
        return;
    }
    set_status(WS_TOUCH, WS_PASS);
    report(WS_TOUCH, "GT911 FW 0x%04x | config 0x%02x | %ux%u\n%s\n%s",
        status.firmware, status.version, status.width, status.height,
        status.changed ? "1024x600 written; full readback verified" : (apply ? "Already 1024x600; no write needed" : "Configuration read; no write"),
        status.changed ? "Check corners and power-cycle retention." : "Use Write 1024x600 to convert an 800x480 panel.");
}

esp_err_t ws_product_reset(ws_i2c_transfer_t transfer)
{
    esp_err_t ret = ws_expander_init(transfer);
    if (ret != ESP_OK) return ret;
    gpio_set_direction(WS_ETH_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(WS_ETH_CS, 1);
    gpio_set_direction(WS_TOUCH_INT, GPIO_MODE_OUTPUT);
    gpio_set_level(WS_TOUCH_INT, 0); /* GT911 selects 0x5d during reset. */
    vTaskDelay(pdMS_TO_TICKS(100));
    uint8_t reset_mask = (1U << WS_EX_TOUCH_RESET) | (1U << WS_EX_LCD_RESET);
    ret = ws_expander_update(reset_mask, reset_mask);
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio_reset_pin(WS_TOUCH_INT);
    return ret;
}
static void info_test(void)
{
    volatile uint8_t *memory = heap_caps_malloc(256, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    bool ok = memory != NULL;
    if (memory) {
        for (unsigned n = 0; n < 256; ++n) memory[n] = (uint8_t)(n ^ 0xa5);
        for (unsigned n = 0; n < 256; ++n) if (memory[n] != (uint8_t)(n ^ 0xa5)) ok = false;
        heap_caps_free((void *)memory);
    }
    report(WS_INFO, "ESP32-S3 | IDF %s\nHeap %u KiB | free PSRAM %u KiB\nPSRAM 256-byte write/read: %s",
        esp_get_idf_version(), (unsigned)(esp_get_free_heap_size() / 1024),
        (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), ok ? "OK" : "FAILED");
    set_status(WS_INFO, ok ? WS_PASS : WS_FAIL);
}
static void i2c_test(void)
{
    /* Raw I2C sends the GT911 16-bit register address most-significant byte first. */
    uint8_t rtc_reg = 0, value = 0, product_reg[] = {0x81, 0x40}, product[4] = {0};
    esp_err_t rtc = i2c_transfer(WS_RTC_ADDRESS, &rtc_reg, 1, &value, 1);
    esp_err_t tp = i2c_transfer(WS_TOUCH_ADDRESS, product_reg, 2, product, sizeof(product));
    esp_err_t ex = ws_expander_check();
    bool known = tp == ESP_OK && memcmp(product, "911", 3) == 0 && (product[3] == 0 || product[3] == '0');
    report(WS_I2C, "RTC: %s | CH422G: %s\nGT911 read: %s | ID %s\nID bytes: %02X %02X %02X %02X",
        esp_err_to_name(rtc), esp_err_to_name(ex), esp_err_to_name(tp),
        tp != ESP_OK ? "NOT READ" : (known ? "MATCH" : "MISMATCH"),
        product[0], product[1], product[2], product[3]);
    set_status(WS_I2C, rtc == ESP_OK && tp == ESP_OK && known && ex == ESP_OK ? WS_PASS : WS_FAIL);
}
static bool rtc_read_valid(ws_rtc_snapshot_t *snapshot)
{
    esp_err_t ret = ws_rtc_read(i2c_transfer, snapshot);
    if (ret != ESP_OK) { report_error(WS_RTC, "Read RTC", ret); return false; }
    ESP_LOGI("ws_rtc", "CTRL1=0x%02x OS=%d STOP=%d EXT_TEST=%d calendar=%d",
        snapshot->raw[0], snapshot->oscillator_stopped, snapshot->clock_stopped,
        snapshot->external_test, snapshot->valid_calendar);
    ESP_LOG_BUFFER_HEX("ws_rtc", snapshot->raw, sizeof(snapshot->raw));
    if (snapshot->oscillator_stopped || snapshot->clock_stopped || snapshot->external_test || !snapshot->valid_calendar) {
        report(WS_RTC, "RTC responds; time is NOT valid\nOS=%d STOP=%d EXT_TEST=%d calendar=%s\nTap Set RTC time using a trusted clock.",
            snapshot->oscillator_stopped, snapshot->clock_stopped, snapshot->external_test,
            snapshot->valid_calendar ? "OK" : "invalid");
        return false;
    }
    return true;
}
static void rtc_test(const ws_rtc_time_t *set_time, bool initialize)
{
    const ws_rtc_time_t factory = WS_RTC_FACTORY_TIME;
    if (initialize) {
        /* PCF85063A startup can take up to 2 s; do not clear OS too early. */
        int64_t remaining = 2200000 - esp_timer_get_time();
        if (remaining > 0) vTaskDelay(pdMS_TO_TICKS((remaining + 999) / 1000));
        bool initialized = false;
        esp_err_t ret = ws_rtc_initialize(i2c_transfer, &initialized);
        if (ret != ESP_OK) { report_error(WS_RTC, "RTC initialization", ret); return; }
        if (initialized) {
            rtc_factory_default = true;
            set_time = &factory;
            ESP_LOGI("ws_rtc", "Invalid clock initialized to factory test baseline (NOT current time)");
        }
    } else if (set_time) {
        esp_err_t ret = ws_rtc_set(i2c_transfer, set_time);
        if (ret != ESP_OK) {
            report(WS_RTC, "Set RTC failed: %s\nTime may be incomplete; restart attempted.\nCheck I2C and set again.", esp_err_to_name(ret));
            return;
        }
        rtc_factory_default = false;
    }
    ws_rtc_snapshot_t first, second;
    if (!rtc_read_valid(&first)) return;
    uint32_t before = ws_rtc_seconds(&first.time);
    if (set_time && (before < ws_rtc_seconds(set_time) || before - ws_rtc_seconds(set_time) > 1)) {
        report(WS_RTC, "RTC write/readback mismatch\nTime NOT verified. Check I2C and set again.");
        return;
    }
    report(WS_RTC, "RTC %s; checking ticking (2 seconds)...", set_time ? "written" : "read");
    vTaskDelay(pdMS_TO_TICKS(2100));
    if (!rtc_read_valid(&second)) return;
    uint32_t after = ws_rtc_seconds(&second.time);
    if (after <= before || after - before > 4) {
        report(WS_RTC, "RTC ticking check FAILED\nCheck oscillator, supply and I2C; then retry.");
        return;
    }
    set_status(WS_RTC, WS_PASS);
    const ws_rtc_time_t *t = &second.time;
    report(WS_RTC, "%04d-%02d-%02d  %02d:%02d:%02d\n%s; ticking OK (+%lu s)\n%s",
        t->year, t->month, t->day, t->hour, t->minute, t->second,
        set_time ? "Set/readback verified" : "Read-only check", (unsigned long)(after - before),
        rtc_factory_default ? "Factory baseline; NOT current time." : "Stored local time; accuracy/retention not tested.");
}
static esp_err_t ethernet_start(void)
{
    if (network_error != ESP_OK) return network_error;
    if (!spi_ready_for_ethernet) return ESP_ERR_INVALID_STATE;
    esp_err_t ret;
    if (ethernet) {
        if (!eth_running) {
            ret = esp_eth_start(ethernet);
            if (ret != ESP_OK) return ret;
            eth_running = true;
            eth_started_at = esp_timer_get_time();
        }
        return ESP_OK;
    }
    ret = set_ex_pin(WS_EX_ETH_RESET, false);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(20));
    ret = set_ex_pin(WS_EX_ETH_RESET, true);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(100));
    spi_device_interface_config_t spi = {.mode = 0, .clock_speed_hz = WS_ETH_SPI_HZ,
        .spics_io_num = WS_ETH_CS, .queue_size = 20};
    eth_w5500_config_t w5500 = ETH_W5500_DEFAULT_CONFIG(storage_spi, &spi);
    w5500.int_gpio_num = -1; /* ETH_INT is routed to the header, not the ESP32. */
    w5500.poll_period_ms = 10;
    eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
    phy_cfg.reset_gpio_num = -1;
    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500, &mac_cfg);
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phy_cfg);
    if (!mac || !phy) {
        if (mac) mac->del(mac);
        if (phy) phy->del(phy);
        return ESP_ERR_NO_MEM;
    }
    esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
    ret = esp_eth_driver_install(&cfg, &ethernet);
    if (ret != ESP_OK) { mac->del(mac); phy->del(phy); ethernet = NULL; return ret; }
    uint8_t address[6];
    ret = esp_read_mac(address, ESP_MAC_ETH);
    if (ret == ESP_OK) ret = esp_eth_ioctl(ethernet, ETH_CMD_S_MAC_ADDR, address);
    if (ret != ESP_OK) goto failed;
    esp_netif_config_t netif_cfg = ESP_NETIF_DEFAULT_ETH();
    ethernet_netif = esp_netif_new(&netif_cfg);
    if (!ethernet_netif) { ret = ESP_ERR_NO_MEM; goto failed; }
    esp_eth_netif_glue_handle_t glue = esp_eth_new_netif_glue(ethernet);
    if (!glue) { ret = ESP_ERR_NO_MEM; goto failed; }
    ret = esp_netif_attach(ethernet_netif, glue);
    if (ret != ESP_OK) { esp_eth_del_netif_glue(glue); goto failed; }
    ret = esp_eth_start(ethernet);
    if (ret != ESP_OK) { esp_eth_del_netif_glue(glue); goto failed; }
    ethernet_mac = mac; ethernet_phy = phy; ethernet_glue = glue;
    eth_running = true;
    eth_started_at = esp_timer_get_time();
    return ESP_OK;
failed:
    if (ethernet_netif) { esp_netif_destroy(ethernet_netif); ethernet_netif = NULL; }
    esp_eth_driver_uninstall(ethernet);
    ethernet = NULL;
    mac->del(mac);
    phy->del(phy);
    return ret;
}
static void eth_test(void)
{
    /* Put any inserted SD card into SPI mode before starting another bus client. */
    if (!sd_attempted) sd_test();
    esp_err_t ret = ethernet_start();
    if (ret != ESP_OK) { report_error(WS_ETH, "W5500 init", ret); return; }
    report(WS_ETH, "W5500 detected. Waiting for link/DHCP...\nConnect a cable to a DHCP router.");
    do {
        esp_netif_ip_info_t ip = {0};
        ret = esp_netif_get_ip_info(ethernet_netif, &ip);
        if (ret == ESP_OK && esp_netif_is_netif_up(ethernet_netif) && ip.ip.addr) {
            set_status(WS_ETH, WS_PASS);
            report(WS_ETH, "Link UP | DHCP " IPSTR "\nGateway " IPSTR "\nLAN ready; Internet is not tested", IP2STR(&ip.ip), IP2STR(&ip.gw));
            return;
        }
        (void)ws_expander_check();
        vTaskDelay(pdMS_TO_TICKS(250));
    } while (esp_timer_get_time() - eth_started_at < 12000000);
    set_status(WS_ETH, WS_FAIL);
    report(WS_ETH, "W5500 detected; %s\nNo DHCP address within 12 s. Check cable/router.\nTap again to retry.",
        esp_netif_is_netif_up(ethernet_netif) ? "link UP" : "link DOWN");
}
typedef struct { esp_netif_ip_info_t ip; int64_t last_expander_check; } speed_context_t;
static bool speed_stopped(void *arg)
{
    speed_context_t *context = arg;
    /* Keep backlight monitoring alive while the worker is occupied by sockets. */
    int64_t now = esp_timer_get_time();
    if (now - context->last_expander_check >= 1000000) {
        (void)ws_expander_check();
        context->last_expander_check = now;
    }
    xSemaphoreTake(state_lock, portMAX_DELAY);
    bool cancelled = speed_cancelled;
    xSemaphoreGive(state_lock);
    esp_netif_ip_info_t current = {0};
    return cancelled || !esp_netif_is_netif_up(ethernet_netif) ||
        esp_netif_get_ip_info(ethernet_netif, &current) != ESP_OK || current.ip.addr != context->ip.ip.addr;
}
static void speed_progress(void *arg, ws_speed_phase_t phase, uint32_t bytes, uint32_t total)
{
    speed_context_t *context = arg;
    if (phase == WS_SPEED_WAIT) {
        report(WS_ETH, "TCP ready: " IPSTR ":%d\nRun ethernet_speed.py on a LAN computer.\nWaiting up to 60 s; Stop cancels.",
            IP2STR(&context->ip.ip), WS_SPEED_PORT);
    } else {
        report(WS_ETH, "%s | %lu / %lu KiB\nMeasuring TCP payload; please wait.\nStop cancels; SD test waits until completion.",
            phase == WS_SPEED_RX ? "PC -> Board" : "Board -> PC",
            (unsigned long)(bytes / 1024), (unsigned long)(total / 1024));
    }
}
static void eth_speed_test(void)
{
    eth_started_at = esp_timer_get_time();
    eth_test();
    set_status(WS_ETH, WS_RUNNING);
    speed_context_t context = {0};
    if (!ethernet_netif || !esp_netif_is_netif_up(ethernet_netif) ||
        esp_netif_get_ip_info(ethernet_netif, &context.ip) != ESP_OK || !context.ip.ip.addr) {
        report(WS_ETH, "Run Ethernet test first to obtain an IP.\nThen start TCP speed test.");
        return;
    }
    ws_speed_config_t config = {.local_address = context.ip.ip.addr, .port = WS_SPEED_PORT,
        .wait_ms = 60000, .idle_ms = 5000, .phase_ms = 120000,
        .cancelled = speed_stopped, .progress = speed_progress, .context = &context};
    ws_speed_result_t result;
    set_status(WS_ETH, WS_RUNNING);
    ws_speed_error_t ret = ws_speed_run(&config, &result);
    if (ret != WS_SPEED_OK) {
        report(WS_ETH, "TCP test incomplete: %s\nSocket errno: %d | No verified speed result.", ws_speed_error_name(ret), result.socket_error);
        return;
    }
    set_status(WS_ETH, WS_PASS);
    report(WS_ETH, "PC -> Board: %.2f Mbps\nBoard -> PC: %.2f Mbps\n%lu KiB each; receiver-measured LAN TCP",
        result.bytes * 8.0 / result.board_rx_us, result.bytes * 8.0 / result.peer_rx_us,
        (unsigned long)(result.bytes / 1024));
}
static esp_err_t ethernet_remove(void)
{
    if (!ethernet) return ESP_OK;
    esp_err_t ret;
    if (eth_running) {
        xSemaphoreTake(ethernet_stopped, 0);
        ret = esp_eth_stop(ethernet);
        if (ret != ESP_OK) return ret;
        eth_running = false;
        if (xSemaphoreTake(ethernet_stopped, pdMS_TO_TICKS(2000)) != pdTRUE) return ESP_ERR_TIMEOUT;
    }
    if (ethernet_glue) {
        ret = esp_eth_del_netif_glue(ethernet_glue);
        if (ret != ESP_OK) return ret;
        ethernet_glue = NULL;
    }
    ret = esp_eth_driver_uninstall(ethernet);
    if (ret != ESP_OK) return ret;
    ethernet = NULL;
    /* del() joins/removes the RX task and SPI device; stop alone can leave a pending RX notification. */
    ethernet_mac->del(ethernet_mac); ethernet_mac = NULL;
    ethernet_phy->del(ethernet_phy); ethernet_phy = NULL;
    if (ethernet_netif) { esp_netif_destroy(ethernet_netif); ethernet_netif = NULL; }
    gpio_set_direction(WS_ETH_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(WS_ETH_CS, 1);
    return set_ex_pin(WS_EX_ETH_RESET, false);
}
static esp_err_t release_sd_bus(unsigned cycles)
{
    esp_err_t ret = set_ex_pin(WS_EX_SD_CS, true);
    if (ret != ESP_OK) return ret;
    /* SD SPI releases DO after clocks with CS high, before W5500 may select. */
    spi_device_interface_config_t config = {.clock_speed_hz = 400000, .mode = 0, .spics_io_num = -1, .queue_size = 1};
    spi_device_handle_t idle;
    ret = spi_bus_add_device(storage_spi, &config, &idle);
    if (ret != ESP_OK) return ret;
    spi_transaction_t clocks = {.flags = SPI_TRANS_USE_TXDATA, .length = 8, .tx_data = {0xff}};
    for (unsigned n = 0; n < cycles && ret == ESP_OK; ++n) ret = spi_device_polling_transmit(idle, &clocks);
    esp_err_t removed = spi_bus_remove_device(idle);
    return ret == ESP_OK ? removed : ret;
}
static void sd_test(void)
{
    sd_attempted = true;
    spi_ready_for_ethernet = false;
    bool resume_eth = eth_running;
    bool unmounted = true;
    esp_err_t ret = ESP_OK;
    /* Fully remove Ethernet before holding SD selected across filesystem operations. */
    if (ethernet) {
        ret = ethernet_remove();
        if (ret != ESP_OK) { report_error(WS_SD, "Remove Ethernet before SD", ret); return; }
        report(WS_ETH, "Temporarily removed for SD test\nShared SPI; DHCP restarts after unmount");
    }
    ret = release_sd_bus(10); /* At least 74 clocks with CS high for SD power-up. */
    if (ret != ESP_OK) { report_error(WS_SD, "SD idle clocks", ret); return; }
    ret = set_ex_pin(WS_EX_SD_CS, false);
    if (ret != ESP_OK) { report_error(WS_SD, "SD select", ret); goto cleanup; }
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = storage_spi;
    host.max_freq_khz = 10000;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.host_id = storage_spi;
    slot.gpio_cs = GPIO_NUM_NC; /* CH422G holds CS while Ethernet is stopped. */
    esp_vfs_fat_sdmmc_mount_config_t mount = {.format_if_mount_failed = false, .max_files = 2, .allocation_unit_size = 0};
    sdmmc_card_t *card = NULL;
    ret = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot, &mount, &card);
    if (ret == ESP_OK) {
        DIR *dir = opendir("/sdcard");
        if (dir) {
            unsigned count = 0;
            errno = 0;
            while (count < 64 && readdir(dir)) { ++count; errno = 0; }
            int read_error = errno;
            int close_error = closedir(dir);
            if (!read_error && !close_error) set_status(WS_SD, WS_PASS);
            else report(WS_SD, "Directory read/close failed: %d/%d", read_error, close_error);
            if (!read_error && !close_error) report(WS_SD, "FAT read OK | %.5s | %llu MiB\nRoot entries sampled (max 64): %u\nNo files written; no auto-format", card->cid.name,
                (unsigned long long)card->csd.capacity * card->csd.sector_size / (1024 * 1024), count);
        } else report(WS_SD, "Mounted, but directory read failed");
        ret = esp_vfs_fat_sdcard_unmount("/sdcard", card);
        if (ret != ESP_OK) { unmounted = false; report_error(WS_SD, "Unmount SD; Ethernet kept stopped", ret); }
    } else report_error(WS_SD, "SD mount (insert FAT32 card)", ret);
cleanup:
    ret = release_sd_bus(1);
    if (ret != ESP_OK) {
        report_error(WS_SD, "SD deselect failed; Ethernet kept stopped", ret);
        return; /* Never start another SPI device with SD still selected. */
    }
    spi_ready_for_ethernet = unmounted;
    if (resume_eth && unmounted) { set_status(WS_ETH, WS_RUNNING); eth_test(); finish_test(WS_ETH); }
}
static esp_err_t rs485_set_baud(uint32_t baud)
{
    /* Hardware owns DE/RE. Rate changes run in the same worker as TX/RX. */
    esp_err_t ret = uart_wait_tx_done(rs485_uart, pdMS_TO_TICKS(500));
    if (ret == ESP_OK) ret = uart_set_baudrate(rs485_uart, baud);
    if (ret != ESP_OK) { report_error(WS_RS485, "Set baud", ret); return ret; }
    rs485_baud = baud;
    xSemaphoreTake(state_lock, portMAX_DELAY);
    state.rs485_baud = baud;
    xSemaphoreGive(state_lock);
    /* Old-rate bytes cannot be compared with the next test. */
    ret = uart_flush_input(rs485_uart);
    if (ret != ESP_OK) { report_error(WS_RS485, "Clear old RX", ret); return ret; }
    if (WS_RS485_ECHO_ONLY) {
        report(WS_RS485, "Listening / raw byte echo | %lu 8N1", (unsigned long)baud);
        ESP_LOGI("ws_echo", "RS485 changed to %lu 8N1; old-rate RX cleared", (unsigned long)baud);
        return ESP_OK;
    }
    report(WS_RS485, "%lu 8N1 | RX cleared\nSet the converter to the same rate.\nRun test checks both CAN/RS485 directions.", (unsigned long)baud);
    return ESP_OK;
}
static bool IRAM_ATTR can_rx_done(twai_node_handle_t node, const twai_rx_done_event_data_t *event, void *ctx)
{
    (void)event; (void)ctx;
    uint8_t bytes[8] = {0};
    twai_frame_t frame = {.buffer = bytes, .buffer_len = sizeof(bytes)};
    BaseType_t woken = pdFALSE;
    if (twai_node_receive_from_isr(node, &frame) == ESP_OK) {
        can_result_t result = {.id = frame.header.id, .length = frame.header.dlc,
            .rtr = frame.header.rtr, .extended = frame.header.ide};
        memcpy(result.bytes, bytes, sizeof(bytes));
        xQueueSendFromISR(can_results, &result, &woken);
    }
    return woken == pdTRUE;
}
static bool IRAM_ATTR can_tx_done(twai_node_handle_t node, const twai_tx_done_event_data_t *event, void *ctx)
{
    (void)node; (void)ctx;
    BaseType_t woken = pdFALSE;
    bool ok = event->is_tx_success;
    xQueueOverwriteFromISR(can_tx_result, &ok, &woken);
    return woken == pdTRUE;
}
static esp_err_t can_init(void)
{
    esp_err_t ret;
    if (!can_node) {
        twai_onchip_node_config_t cfg = {
            .io_cfg = {.tx = WS_CAN_TX, .rx = WS_CAN_RX, .quanta_clk_out = -1, .bus_off_indicator = -1},
            .bit_timing.bitrate = WS_CAN_BITRATE, .fail_retry_cnt = 0, .tx_queue_depth = 1,
        };
        ret = twai_new_node_onchip(&cfg, &can_node);
        if (ret != ESP_OK) { return ret; }
        twai_mask_filter_config_t filter = {.id = 0, .mask = 0, .is_ext = false};
        ret = twai_node_config_mask_filter(can_node, 0, &filter);
        twai_event_callbacks_t callbacks = {.on_rx_done = can_rx_done, .on_tx_done = can_tx_done};
        if (ret == ESP_OK) ret = twai_node_register_event_callbacks(can_node, &callbacks, NULL);
        if (ret == ESP_OK) ret = twai_node_enable(can_node);
        if (ret != ESP_OK) {
            twai_node_delete(can_node); can_node = NULL;
            return ret;
        }
    }
    return ESP_OK;
}
static void bridge_failed(const char *message)
{
    ESP_LOGE("ws_bridge", "%s", message);
    report(WS_RS485, "%s", message);
    report(WS_CAN, "%s", message);
    set_status(WS_RS485, WS_FAIL);
    set_status(WS_CAN, WS_FAIL);
}
static void bridge_test(void)
{
    set_status(WS_RS485, WS_RUNNING);
    set_status(WS_CAN, WS_RUNNING);
    report(WS_RS485, "1/2 CAN -> RS485: waiting for 8 exact bytes...");
    report(WS_CAN, "1/2 CAN -> RS485 | ID 0x678 | 250 kbit/s");
    esp_err_t ret = can_init();
    if (ret != ESP_OK) { ESP_LOGE("ws_auto", "CAN init: %s", esp_err_to_name(ret)); bridge_failed("CAN initialization failed; see serial log"); return; }
    twai_node_status_t status;
    ret = twai_node_get_info(can_node, &status, NULL);
    if (ret != ESP_OK) { bridge_failed("Cannot read CAN status"); return; }
    if (status.state == TWAI_ERROR_BUS_OFF) {
        (void)twai_node_recover(can_node);
        bridge_failed("CAN bus-off; check wiring/termination and retry"); return;
    }
    if (twai_node_transmit_wait_all_done(can_node, 500) != ESP_OK) {
        bridge_failed("Previous CAN TX pending; retry after bus recovers"); return;
    }
    /* Flush previous traffic before generating fresh, direction-specific data. */
    if (uart_flush_input(rs485_uart) != ESP_OK) { bridge_failed("Cannot clear RS485 RX"); return; }
    xQueueReset(can_results);
    xQueueReset(can_tx_result);
    uint32_t nonce = esp_random();
    ws_bridge_payload(nonce, false, can_payload);
    uint8_t reverse[WS_BRIDGE_BYTES];
    ws_bridge_payload(nonce, true, reverse);
    ESP_LOGI("ws_bridge", "Start: RS485 %lu 8N1, CAN %u bit/s, standard ID 0x%lx (%lu), DLC %u",
        (unsigned long)rs485_baud, (unsigned)WS_CAN_BITRATE,
        (unsigned long)WS_BRIDGE_ID, (unsigned long)WS_BRIDGE_ID, (unsigned)WS_BRIDGE_BYTES);
    ESP_LOGI("ws_bridge", "1/2 CAN TX / expected RS485 RX: %.8s", can_payload);
    ESP_LOG_BUFFER_HEX("ws_bridge", can_payload, sizeof(can_payload));
    ret = twai_node_transmit(can_node, &can_frame, 100);
    bool ack = false;
    if (ret != ESP_OK || twai_node_transmit_wait_all_done(can_node, 1000) != ESP_OK ||
        xQueueReceive(can_tx_result, &ack, pdMS_TO_TICKS(100)) != pdTRUE || !ack) {
        bridge_failed("CAN -> RS485 FAILED: CAN TX/no ACK"); return;
    }
    ws_bridge_stream_t serial = {0};
    int64_t deadline = esp_timer_get_time() + 2000000;
    int64_t complete_at = 0;
    while (esp_timer_get_time() < deadline) {
        monitor_expander();
        uint8_t bytes[32];
        int count = uart_read_bytes(rs485_uart, bytes, sizeof(bytes), pdMS_TO_TICKS(20));
        if (count < 0) { bridge_failed("CAN -> RS485 FAILED: UART read"); return; }
        if (count > 0) {
            ESP_LOGI("ws_bridge", "1/2 RS485 RX chunk: %d bytes", count);
            ESP_LOG_BUFFER_HEX("ws_bridge", bytes, count);
            ws_bridge_feed(&serial, can_payload, bytes, count);
        }
        if (serial.mismatch) { bridge_failed("CAN -> RS485 FAILED: data/length mismatch"); return; }
        if (ws_bridge_serial_ok(&serial)) {
            if (!complete_at) complete_at = esp_timer_get_time();
            if (esp_timer_get_time() - complete_at >= 50000) break;
        }
    }
    if (!ws_bridge_serial_ok(&serial)) { bridge_failed("CAN -> RS485 FAILED: RX timeout/incomplete data"); return; }
    ESP_LOGI("ws_bridge", "1/2 PASS: CAN TX ACK and exact RS485 RX verified");
    /* Different payload means local echoes cannot satisfy the reverse test. */
    xQueueReset(can_results);
    report(WS_RS485, "1/2 verified | 2/2 RS485 -> CAN: sending...");
    report(WS_CAN, "1/2 verified | 2/2 checking ID, length and payload...");
    ESP_LOGI("ws_bridge", "2/2 RS485 TX / expected CAN RX: %.8s", reverse);
    ESP_LOG_BUFFER_HEX("ws_bridge", reverse, sizeof(reverse));
    int written = uart_write_bytes(rs485_uart, reverse, sizeof(reverse));
    if (written != sizeof(reverse) || uart_wait_tx_done(rs485_uart, pdMS_TO_TICKS(500)) != ESP_OK) {
        bridge_failed("RS485 -> CAN FAILED: UART TX"); return;
    }
    deadline = esp_timer_get_time() + 2000000;
    bool matched = false;
    unsigned ignored = 0;
    can_result_t first_rejected = {0};
    while (esp_timer_get_time() < deadline) {
        monitor_expander();
        can_result_t frame;
        if (xQueueReceive(can_results, &frame, pdMS_TO_TICKS(20)) != pdTRUE) continue;
        const char *reason = ws_bridge_can_error(frame.id, frame.extended, frame.rtr, frame.length, frame.bytes, reverse);
        /* Bounded logs keep unrelated bus traffic from flooding the monitor. */
        if (!reason || ignored < 8) {
            ESP_LOGI("ws_bridge", "2/2 CAN RX: ID=0x%lx (%lu) %s %s DLC=%u | %s",
                (unsigned long)frame.id, (unsigned long)frame.id, frame.extended ? "EXT" : "STD",
                frame.rtr ? "RTR" : "DATA", frame.length, reason ? reason : "MATCH");
            if (!frame.rtr) ESP_LOG_BUFFER_HEX("ws_bridge", frame.bytes,
                frame.length < sizeof(frame.bytes) ? frame.length : sizeof(frame.bytes));
        }
        if (!reason) {
            matched = true; break;
        }
        if (!ignored) first_rejected = frame;
        ++ignored;
    }
    if (!matched) {
        if (!ignored) bridge_failed("RS485 -> CAN FAILED: RX timeout");
        else {
            char hex[25] = {0}, message[192];
            unsigned length = first_rejected.rtr ? 0 : first_rejected.length;
            if (length > sizeof(first_rejected.bytes)) length = sizeof(first_rejected.bytes);
            for (unsigned n = 0; n < length; ++n)
                snprintf(hex + n * 3, sizeof(hex) - n * 3, "%02X ", first_rejected.bytes[n]);
            snprintf(message, sizeof(message), "RS485->CAN FAIL: first RX %s (%u rejected)\nID 0x%lx %s %s DLC %u\nHEX: %s",
                ws_bridge_can_error(first_rejected.id, first_rejected.extended, first_rejected.rtr,
                    first_rejected.length, first_rejected.bytes, reverse), ignored,
                (unsigned long)first_rejected.id, first_rejected.extended ? "EXT" : "STD",
                first_rejected.rtr ? "RTR" : "DATA", first_rejected.length, length ? hex : "(no data)");
            bridge_failed(message);
            ESP_LOGI("ws_bridge", "Expected: ID=0x%lx STD DATA DLC=8, %.8s; first RX shown, see sampled frames above",
                (unsigned long)WS_BRIDGE_ID, reverse);
        }
        return;
    }
    ESP_LOGI("ws_bridge", "2/2 PASS: exact CAN RX verified; both directions PASS");
    report(WS_RS485, "Both directions verified | %lu 8N1\nCAN -> RS485: %.8s\nRS485 -> CAN: %.8s", (unsigned long)rs485_baud, can_payload, reverse);
    report(WS_CAN, "Both directions verified | 250 kbit/s\nStandard ID 0x678 | DLC 8\nTX ACK + exact RX payload confirmed");
    set_status(WS_RS485, WS_PASS);
    set_status(WS_CAN, WS_PASS);
}
static esp_err_t wifi_initialize(void)
{
    if (!wifi_ready) {
        esp_netif_t *sta = esp_netif_create_default_wifi_sta();
        if (!sta) return ESP_ERR_NO_MEM;
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        esp_err_t ret = esp_wifi_init(&cfg);
        bool initialized = ret == ESP_OK;
        if (ret == ESP_OK) ret = esp_wifi_set_storage(WIFI_STORAGE_RAM);
        if (ret == ESP_OK) ret = esp_wifi_set_mode(WIFI_MODE_STA);
        if (ret != ESP_OK) {
            if (initialized) (void)esp_wifi_deinit();
            esp_netif_destroy_default_wifi(sta);
            return ret;
        }
        wifi_ready = true;
    }
    return ESP_OK;
}
#ifndef ARDUINO
static esp_err_t wifi_prepare_before_display(void)
{
    if (network_error != ESP_OK) return network_error;
    ESP_LOGI("ws_wifi", "Preparing Wi-Fi/NVS before LCD startup");
    esp_err_t ret = wifi_initialize();
    /* esp_wifi_start performs PHY calibration and saves it if necessary.
     * Keep the initialized driver for later scans; stop RF before LCD startup.
     * Merely setting WIFI_STORAGE_RAM does not disable PHY calibration storage. */
    if (ret == ESP_OK) ret = esp_wifi_start();
    if (ret == ESP_OK) ret = esp_wifi_stop();
    if (ret == ESP_OK) ESP_LOGI("ws_wifi", "Wi-Fi preparation complete; radio stopped; LCD may start");
    return ret;
}
#endif
static void wifi_test(void)
{
    if (network_error != ESP_OK) { report_error(WS_WIFI, "Network init", network_error); return; }
    /* Do not retry failed first-time setup while LCD/LVGL are running. */
    if (wifi_startup_error != ESP_OK) { report_error(WS_WIFI, "Wi-Fi startup (restart to retry)", wifi_startup_error); return; }
    esp_err_t initialized = wifi_initialize();
    if (initialized != ESP_OK) { report_error(WS_WIFI, "Wi-Fi init", initialized); return; }
    esp_err_t ret = esp_wifi_start();
    if (ret != ESP_OK) { report_error(WS_WIFI, "Wi-Fi start", ret); return; }
    wifi_scan_config_t scan = {.show_hidden = false, .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active = {.min = 60, .max = 120}};
    ret = esp_wifi_scan_start(&scan, true);
    if (ret != ESP_OK) { (void)esp_wifi_stop(); report_error(WS_WIFI, "Wi-Fi scan", ret); return; }
    uint16_t total = 0, n = 1;
    wifi_ap_record_t ap = {0};
    ret = esp_wifi_scan_get_ap_num(&total);
    if (ret == ESP_OK) ret = esp_wifi_scan_get_ap_records(&n, &ap);
    esp_err_t stopped = esp_wifi_stop();
    if (ret == ESP_OK) ret = stopped;
    if (ret != ESP_OK) { (void)esp_wifi_clear_ap_list(); report_error(WS_WIFI, "Wi-Fi results/stop", ret); return; }
    set_status(WS_WIFI, total ? WS_PASS : WS_FAIL);
    report(WS_WIFI, "Scan complete: %u access points\nStrongest: %.32s (%d dBm)\nScan only; no credentials saved", total, total ? (char *)ap.ssid : "none", total ? ap.rssi : 0);
}
static void run_command(const test_command_t *command)
{
    ws_test_id_t id = command->id;
    set_status(id, WS_RUNNING);
    report(id, "Testing...");
    switch (id) {
        case WS_INFO: info_test(); break;
        case WS_I2C: i2c_test(); break;
        case WS_RTC: rtc_test(command->set_rtc ? &command->rtc : NULL, command->init_rtc); break;
        case WS_SD: sd_test(); break;
        case WS_ETH:
            if (command->speed) eth_speed_test();
            else { eth_started_at = esp_timer_get_time(); eth_test(); }
            break;
        case WS_RS485:
            if (command->baud) {
                if (rs485_set_baud(command->baud) == ESP_OK) {
                    set_status(id, WS_PENDING); set_status(WS_CAN, WS_PENDING);
                }
                return;
            }
            bridge_test(); finish_test(WS_CAN); break;
        case WS_CAN: bridge_test(); finish_test(WS_RS485); break;
        case WS_WIFI: wifi_test(); break;
        case WS_TOUCH: touch_config_test(command->program_touch); break;
        default: return;
    }
    finish_test(id);
}
static void automatic_tests(void)
{
    int64_t started = esp_timer_get_time();
    xSemaphoreTake(state_lock, portMAX_DELAY);
    ++state.round;
    state.elapsed_ms = 0;
    auto_started = started;
    for (unsigned n = 0; n < WS_TEST_COUNT; ++n) {
        state.status[n] = WS_PENDING;
        snprintf(state.line[n], sizeof(state.line[n]), "Waiting for automatic test");
    }
    xSemaphoreGive(state_lock);
    /* A retest must also release any previous manual Ethernet session. */
    esp_err_t removed = ethernet_remove();
    const ws_test_id_t first[] = {WS_INFO, WS_I2C, WS_SD};
    for (unsigned n = 0; n < sizeof(first) / sizeof(first[0]); ++n) {
        test_command_t command = {.id = first[n]};
        run_command(&command);
    }
    set_status(WS_ETH, WS_RUNNING);
    esp_err_t eth_ret = removed;
    if (eth_ret == ESP_OK) {
        /* Ethernet needs a released SPI bus, not a mounted/working SD card.
         * ethernet_start() checks spi_ready_for_ethernet, set only after SD
         * cleanup/deselect succeeds, including the no-card mount failure. */
        report(WS_ETH, "Starting link/DHCP while other tests run...");
        eth_ret = ethernet_start();
    }
    if (eth_ret != ESP_OK) report_error(WS_ETH, "ETH init or shared SPI release failed", eth_ret);
    const ws_test_id_t rest[] = {WS_RTC, WS_WIFI, WS_RS485};
    for (unsigned n = 0; n < sizeof(rest) / sizeof(rest[0]); ++n) {
        test_command_t command = {.id = rest[n], .init_rtc = rest[n] == WS_RTC};
        if (rest[n] == WS_RS485) {
            if (rs485_set_baud(WS_UART_BAUD) != ESP_OK) { bridge_failed("Cannot select automatic RS485 baud rate"); continue; }
        }
        run_command(&command);
        (void)ws_expander_check();
    }
    if (eth_ret == ESP_OK) { eth_test(); finish_test(WS_ETH); }
    /* Keep the finished manufacturing screen quiet; tools may reopen Ethernet. */
    esp_netif_ip_info_t verified_ip = {0};
    if (ethernet_netif) (void)esp_netif_get_ip_info(ethernet_netif, &verified_ip);
    removed = ethernet_remove();
    if (removed != ESP_OK) report_error(WS_ETH, "Ethernet cleanup", removed);
    else {
        ws_snapshot_t snapshot;
        ws_tests_snapshot(&snapshot);
        if (snapshot.status[WS_ETH] == WS_PASS)
            report(WS_ETH, "Link + DHCP verified: " IPSTR "\nTest finished; Ethernet stopped\nTools can reopen it for TCP speed test", IP2STR(&verified_ip.ip));
    }
    esp_err_t io_check = ws_expander_check();
    if (io_check != ESP_OK) report_error(WS_I2C, "Final CH422G state check", io_check);
    test_command_t touch = {.id = WS_TOUCH};
    run_command(&touch);
    xSemaphoreTake(state_lock, portMAX_DELAY);
    state.elapsed_ms = (uint32_t)((esp_timer_get_time() - started) / 1000);
    state.automatic = false;
    unsigned passed = 0;
    for (unsigned n = 0; n < WS_TOUCH; ++n) if (state.status[n] == WS_PASS) ++passed;
    ESP_LOGI("ws_auto", "Round %lu: %u/8 PASS, %lu ms", (unsigned long)state.round, passed, (unsigned long)state.elapsed_ms);
    xSemaphoreGive(state_lock);
}
static int echo_read(void *context, uint8_t *bytes, size_t length)
{
    (void)context;
    /* A following zero-length read establishes at least 20 ms of bus silence. */
    return uart_read_bytes(rs485_uart, bytes, length, pdMS_TO_TICKS(20));
}
static int echo_write(void *context, const uint8_t *bytes, size_t length)
{
    (void)context;
    return uart_write_bytes(rs485_uart, bytes, length);
}
static bool echo_drain(void *context, size_t length)
{
    (void)context;
    uint32_t wait_ms = (uint32_t)((length * 10000ULL + rs485_baud - 1) / rs485_baud) + 500;
    return uart_wait_tx_done(rs485_uart, pdMS_TO_TICKS(wait_ms)) == ESP_OK;
}
static void rs485_echo_worker(void)
{
    static ws_echo_t echo;
    const ws_echo_io_t io = {.read = echo_read, .write = echo_write, .drain = echo_drain};
    report(WS_RS485, "Listening / raw byte echo | %lu 8N1", (unsigned long)rs485_baud);
    ESP_LOGI("ws_echo", "RS485-only: %lu 8N1, echo after 20 ms idle; max burst %u bytes",
        (unsigned long)rs485_baud, (unsigned)WS_ECHO_CAPACITY);
    for (;;) {
        /* Finish the current RX burst and its TX before changing the rate. */
        test_command_t command;
        if (!echo.length && !echo.overflow && !echo.discard && xQueueReceive(commands, &command, 0) == pdTRUE) {
            if (command.id == WS_RS485 && command.baud) (void)rs485_set_baud(command.baud);
            xSemaphoreTake(state_lock, portMAX_DELAY);
            state.busy = false;
            xSemaphoreGive(state_lock);
        }
        ws_echo_result_t result = ws_echo_poll(&echo, &io);
        if (result == WS_ECHO_IDLE) continue;
        xSemaphoreTake(state_lock, portMAX_DELAY);
        state.echo_rx_bytes = echo.rx_bytes;
        state.echo_tx_bytes = echo.tx_bytes;
        state.echo_errors = echo.errors;
        state.echo_sample_length = echo.sample_length;
        memcpy(state.echo_sample, echo.sample, echo.sample_length);
        xSemaphoreGive(state_lock);
        if (result == WS_ECHO_SENT) report(WS_RS485, "Echo sent unchanged; listening for next burst");
        else if (result == WS_ECHO_RECEIVING)
            report(WS_RS485, echo.overflow || echo.discard ? "Discarding invalid/oversized burst until bus is quiet" :
                "Receiving; waiting for bus silence before echo");
        else if (result >= WS_ECHO_READ_ERROR) {
            const char *reason = result == WS_ECHO_READ_ERROR ? "UART read failed" :
                result == WS_ECHO_OVERFLOW ? "Burst exceeds 4096 bytes; NOT echoed" :
                result == WS_ECHO_WRITE_ERROR ? "UART TX failed; may be partially sent" : "UART TX completion timed out";
            report(WS_RS485, "%s", reason);
            ESP_LOGE("ws_echo", "%s", reason);
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}
static void worker(void *arg)
{
    (void)arg;
    if (WS_RS485_ECHO_ONLY) {
        rs485_echo_worker();
        return;
    }
    /* Comprehensive worker; RS485-only mode returns above. */
    int64_t last_expander_check = 0;
    for (;;) {
        int64_t now = esp_timer_get_time();
        if (now - last_expander_check >= 1000000) {
            (void)ws_expander_check();
            last_expander_check = now;
        }
        test_command_t command;
        if (xQueueReceive(commands, &command, pdMS_TO_TICKS(50)) == pdTRUE) {
            xSemaphoreTake(state_lock, portMAX_DELAY); state.busy = true; xSemaphoreGive(state_lock);
            if (command.automatic) automatic_tests();
            else run_command(&command);
            xSemaphoreTake(state_lock, portMAX_DELAY);
            state.busy = false;
            if (command.speed) state.eth_speed_active = false;
            xSemaphoreGive(state_lock);
        }
        /* Discard unsolicited traffic, preserving the last verified test result. */
        uint8_t data[32];
        (void)uart_read_bytes(rs485_uart, data, sizeof(data), 0);
        can_result_t frame;
        for (unsigned n = 0; n < 16 && xQueueReceive(can_results, &frame, 0) == pdTRUE; ++n) {}
    }
}
static void network_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    /* Events describe live link state; they must not overwrite completed verdicts. */
    if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP) {
        ip_event_got_ip_t *event = data;
        ESP_LOGI("ws_ethernet", "DHCP " IPSTR, IP2STR(&event->ip_info.ip));
    } else if (base == ETH_EVENT) {
        if (id == ETHERNET_EVENT_DISCONNECTED) ESP_LOGI("ws_ethernet", "Link DOWN");
        if (id == ETHERNET_EVENT_CONNECTED) ESP_LOGI("ws_ethernet", "Link UP");
        if (id == ETHERNET_EVENT_STOP) xSemaphoreGive(ethernet_stopped);
    }
}
esp_err_t ws_tests_start(spi_host_device_t spi, uart_port_t uart, ws_i2c_transfer_t i2c, ws_expander_pin_t ex_pin)
{
    storage_spi = spi; rs485_uart = uart; i2c_transfer = i2c; set_ex_pin = ex_pin;
    state_lock = xSemaphoreCreateMutex();
    commands = xQueueCreate(WS_TEST_COUNT, sizeof(test_command_t));
    if (!state_lock || !commands) return ESP_ERR_NO_MEM;
    state.rs485_baud = rs485_baud;
    if (!WS_RS485_ECHO_ONLY) {
        /* Initialize resources used by the comprehensive tests. */
        ethernet_stopped = xSemaphoreCreateBinary();
        can_results = xQueueCreate(16, sizeof(can_result_t));
        can_tx_result = xQueueCreate(1, sizeof(bool));
        if (!state_lock || !commands || !can_results || !can_tx_result || !ethernet_stopped) return ESP_ERR_NO_MEM;
        for (int n = 0; n < WS_TEST_COUNT; ++n) report(n, "Waiting for automatic test");
        state.rs485_baud = rs485_baud;
        esp_err_t ret = nvs_flash_init();
        /* Never erase user NVS automatically to recover a failed initialization. */
        if (ret == ESP_OK) ret = esp_netif_init();
        if (ret == ESP_OK) {
            ret = esp_event_loop_create_default();
            if (ret == ESP_ERR_INVALID_STATE) ret = ESP_OK;
        }
        if (ret == ESP_OK) ret = esp_event_handler_instance_register(ETH_EVENT, ESP_EVENT_ANY_ID, network_event, NULL, &eth_events);
        if (ret == ESP_OK) ret = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, network_event, NULL, &ip_events);
        network_error = ret;
        if (ret != ESP_OK) {
            report_error(WS_ETH, "Network init", ret);
            report_error(WS_WIFI, "Network init", ret);
        }
#ifndef ARDUINO
        /* IDF board startup calls us before creating the RGB panel. No test
         * worker or LVGL task is running during first-time Wi-Fi/NVS writes. */
        wifi_startup_error = wifi_prepare_before_display();
        if (wifi_startup_error != ESP_OK) {
            ESP_LOGE("ws_wifi", "Pre-display preparation failed: %s", esp_err_to_name(wifi_startup_error));
            report_error(WS_WIFI, "Wi-Fi startup (restart to retry)", wifi_startup_error);
        }
#endif
    }
    if (xTaskCreate(worker, "board_tests", 8192, NULL, 3, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}
