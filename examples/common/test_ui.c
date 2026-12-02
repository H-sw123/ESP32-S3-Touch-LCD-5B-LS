#include "test_ui.h"
#include "board_tests.h"
#include "waveshare_hw.h"
#include <stdint.h>
#include <stdio.h>

static const char *names[] = {"System", "I2C devices", "RTC clock", "SD card", "Ethernet", "RS485", "CAN / TWAI", "Wi-Fi scan", "Screen / Touch"};
static const char *help[] = {
    "Check heap and a small PSRAM write/read sample. This is not a full memory stress test.",
    "Read known device registers. No blind scan writes to the CH422G control addresses.",
    "Invalid RTC gets a factory test time at startup. Use Set RTC time for the actual local time.",
    "Insert a FAT32 microSD card. Read-only test; Ethernet pauses while SD owns SPI.",
    "Get an IP with Run test, then start TCP speed test. Run ethernet_speed.py on a computer on the same LAN.",
    "Transparent CAN/serial converter: 115200 8N1, CAN 250 kbit/s, standard ID 0x678. Run checks both directions.",
    "Connect the converter to CAN and RS485. Both directions must match all 8 bytes. Check bus termination.",
    "Scan nearby access points. Does not join a network or store Wi-Fi credentials.",
    "Startup converts an 800x480 GT911 to 1024x600. Write 1024x600 retries the update; keep power connected."
};
static lv_obj_t *title, *result, *hint, *run, *busy, *coordinates, *bars;
static lv_obj_t *rs_rates[2], *rs_rate_label;
static lv_obj_t *rtc_set, *rtc_dialog, *rtc_input, *rtc_error;
static lv_obj_t *touch_program;
static lv_obj_t *eth_speed, *eth_stop;
static const uint32_t rs_bauds[] = {9600, 115200};
static unsigned selected = WS_INFO;
static lv_obj_t *dashboard, *summary, *retest, *marker;
static lv_obj_t *test_status[WS_TOUCH], *test_detail[WS_TOUCH];
static const char *status_names[] = {"WAIT", "RUNNING", "PASS", "FAIL"};
static const uint32_t status_colors[] = {0x91a2b8, 0xffc857, 0x50df9a, 0xff7676};

static void refresh(lv_timer_t *timer)
{
    (void)timer;
    ws_snapshot_t snapshot;
    ws_tests_snapshot(&snapshot);
    if (selected < WS_TEST_COUNT) lv_label_set_text(result, snapshot.line[selected]);
    lv_label_set_text(busy, snapshot.busy ? "TEST RUNNING" : "READY");
    unsigned passed = 0, failed = 0;
    for (unsigned n = 0; n < WS_TOUCH; ++n) {
        ws_test_status_t status = snapshot.status[n];
        passed += status == WS_PASS;
        failed += status == WS_FAIL;
        lv_label_set_text_fmt(test_status[n], "%s   %s", names[n], status_names[status]);
        lv_obj_set_style_text_color(test_status[n], lv_color_hex(status_colors[status]), 0);
        lv_label_set_text(test_detail[n], snapshot.line[n]);
    }
    lv_label_set_text_fmt(summary, "Round %lu | %u/8 PASS | %u FAIL | %s | %lu.%lu s",
        (unsigned long)snapshot.round, passed, failed,
        snapshot.busy ? "RUNNING" : (passed == 8 ? "ALL PASS" : (failed ? "CHECK FAILED ITEMS" : "READY")),
        (unsigned long)(snapshot.elapsed_ms / 1000), (unsigned long)((snapshot.elapsed_ms % 1000) / 100));
    if (snapshot.busy || snapshot.automatic) lv_obj_add_state(retest, LV_STATE_DISABLED);
    else lv_obj_remove_state(retest, LV_STATE_DISABLED);
    if (snapshot.busy) lv_obj_add_state(run, LV_STATE_DISABLED);
    else lv_obj_remove_state(run, LV_STATE_DISABLED);
    if (snapshot.busy) lv_obj_add_state(rtc_set, LV_STATE_DISABLED);
    else lv_obj_remove_state(rtc_set, LV_STATE_DISABLED);
    if (snapshot.busy) lv_obj_add_state(touch_program, LV_STATE_DISABLED);
    else lv_obj_remove_state(touch_program, LV_STATE_DISABLED);
    if (snapshot.busy || snapshot.eth_speed_active) lv_obj_add_state(eth_speed, LV_STATE_DISABLED);
    else lv_obj_remove_state(eth_speed, LV_STATE_DISABLED);
    if (snapshot.eth_speed_active) lv_obj_remove_state(eth_stop, LV_STATE_DISABLED);
    else lv_obj_add_state(eth_stop, LV_STATE_DISABLED);
    lv_label_set_text_fmt(rs_rate_label, "RS485 active: %lu baud / 8N1", (unsigned long)snapshot.rs485_baud);
    for (unsigned n = 0; n < 2; ++n) {
        if (snapshot.busy) lv_obj_add_state(rs_rates[n], LV_STATE_DISABLED);
        else lv_obj_remove_state(rs_rates[n], LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(rs_rates[n], lv_color_hex(snapshot.rs485_baud == rs_bauds[n] ? 0x167e88 : 0x243950), 0);
    }
}
static void select_page(lv_event_t *e)
{
    selected = (uintptr_t)lv_event_get_user_data(e);
    lv_label_set_text(title, names[selected]);
    lv_label_set_text(hint, help[selected]);
    bool display = selected == WS_TOUCH;
    lv_obj_set_pos(result, 196, display ? 478 : 180);
    lv_obj_set_style_text_line_space(result, display ? 2 : 12, 0);
    lv_obj_set_pos(run, 196, display ? 416 : 336);
    lv_obj_set_hidden(touch_program, !display);
    lv_obj_set_hidden(rtc_set, selected != WS_RTC);
    lv_obj_set_hidden(eth_speed, selected != WS_ETH);
    lv_obj_set_hidden(eth_stop, selected != WS_ETH);
    lv_obj_set_hidden(rs_rate_label, selected != WS_RS485);
    for (unsigned n = 0; n < 2; ++n) lv_obj_set_hidden(rs_rates[n], selected != WS_RS485);
    lv_obj_set_hidden(bars, !display);
    refresh(NULL);
}
static void run_test(lv_event_t *e)
{
    (void)e;
    if (selected < WS_TEST_COUNT && !ws_test_request(selected))
        lv_label_set_text(result, "Another test is running. Try again shortly.");
}
static void change_rs_rate(lv_event_t *e)
{
    unsigned index = (uintptr_t)lv_event_get_user_data(e);
    if (!ws_rs485_baud_request(rs_bauds[index]))
        lv_label_set_text(result, "Another test is running. Try changing the rate when ready.");
}
static void program_touch(lv_event_t *e)
{
    (void)e;
    if (!ws_touch_program_request()) lv_label_set_text(result, "Another test is running. Try again shortly.");
}
static void start_eth_speed(lv_event_t *e)
{
    (void)e;
    if (!ws_eth_speed_request()) lv_label_set_text(result, "Another test is running; try again when ready.");
}
static void stop_eth_speed(lv_event_t *e)
{
    (void)e;
    ws_eth_speed_cancel();
}
static void close_rtc_dialog(lv_event_t *e)
{
    (void)e;
    lv_obj_delete(rtc_dialog);
    rtc_dialog = rtc_input = rtc_error = NULL;
}
static void apply_rtc_time(lv_event_t *e)
{
    ws_rtc_time_t time;
    if (!ws_rtc_parse(lv_textarea_get_text(rtc_input), &time)) {
        lv_label_set_text(rtc_error, "Invalid date/time. Enter 14 digits; check day, leap year and 24-hour time.");
        return;
    }
    ws_snapshot_t snapshot;
    ws_tests_snapshot(&snapshot);
    if (snapshot.busy || !ws_rtc_set_request(&time)) {
        lv_label_set_text(rtc_error, "Another test is running. Wait and update the time before applying.");
        return;
    }
    close_rtc_dialog(e);
    lv_label_set_text(result, "RTC setting queued; checking readback and ticking...");
}
static void open_rtc_dialog(lv_event_t *e)
{
    (void)e;
    if (rtc_dialog) return;
    rtc_dialog = lv_obj_create(lv_layer_top());
    lv_obj_set_size(rtc_dialog, WS_WIDTH, WS_HEIGHT);
    lv_obj_set_style_pad_all(rtc_dialog, 0, 0);
    lv_obj_set_style_border_width(rtc_dialog, 0, 0);
    lv_obj_set_style_radius(rtc_dialog, 0, 0);
    lv_obj_set_style_bg_color(rtc_dialog, lv_color_hex(0x101827), 0);
    lv_obj_set_style_bg_opa(rtc_dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(rtc_dialog, lv_color_hex(0xeaf0f8), 0);
    lv_obj_set_scrollable(rtc_dialog, false);
    lv_obj_t *instructions = lv_label_create(rtc_dialog);
    lv_obj_set_pos(instructions, 24, 24);
    lv_obj_set_width(instructions, WS_WIDTH - 48);
    lv_label_set_text(instructions,
        "Set RTC from a trusted current local clock\n\n"
        "Enter 14 digits: YYYYMMDDhhmmss (24-hour; years 2000-2099).\n"
        "Apply writes the RTC and checks ticking. Cancel preserves the existing time.");
    rtc_input = lv_textarea_create(rtc_dialog);
    lv_obj_set_pos(rtc_input, 24, 130);
    lv_obj_set_size(rtc_input, WS_WIDTH - 48, 50);
    lv_textarea_set_one_line(rtc_input, true);
    lv_textarea_set_accepted_chars(rtc_input, "0123456789");
    lv_textarea_set_max_length(rtc_input, 14);
    lv_textarea_set_placeholder_text(rtc_input, "YYYYMMDDhhmmss");
    rtc_error = lv_label_create(rtc_dialog);
    lv_obj_set_pos(rtc_error, 24, 195);
    lv_obj_set_width(rtc_error, WS_WIDTH - 48);
    lv_label_set_text(rtc_error, "");
    lv_obj_t *apply = lv_button_create(rtc_dialog);
    lv_obj_set_pos(apply, 24, 240);
    lv_obj_set_size(apply, 210, 48);
    lv_obj_add_event_cb(apply, apply_rtc_time, LV_EVENT_CLICKED, NULL);
    lv_obj_t *label = lv_label_create(apply);
    lv_label_set_text(label, "Apply / Check ticking");
    lv_obj_center(label);
    lv_obj_t *cancel = lv_button_create(rtc_dialog);
    lv_obj_set_pos(cancel, 258, 240);
    lv_obj_set_size(cancel, 180, 48);
    lv_obj_add_event_cb(cancel, close_rtc_dialog, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(cancel);
    lv_label_set_text(label, "Cancel");
    lv_obj_center(label);
    lv_obj_t *keyboard = lv_keyboard_create(rtc_dialog);
    lv_obj_set_size(keyboard, WS_WIDTH, WS_HEIGHT - 310);
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_NUMBER);
    lv_keyboard_set_textarea(keyboard, rtc_input);
    lv_obj_add_event_cb(keyboard, apply_rtc_time, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keyboard, close_rtc_dialog, LV_EVENT_CANCEL, NULL);
}
static void show_summary(lv_event_t *e)
{
    (void)e;
    lv_obj_set_hidden(dashboard, false);
}
static void show_tools(lv_event_t *e)
{
    (void)e;
    lv_obj_set_hidden(dashboard, true);
}
static void run_all(lv_event_t *e)
{
    (void)e;
    if (!ws_tests_auto_request()) lv_label_set_text(summary, "Another test is running; wait and retry.");
}
static void track_touch(lv_timer_t *timer)
{
    (void)timer;
    lv_indev_t *indev = NULL;
    while ((indev = lv_indev_get_next(indev))) {
        if (lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER || lv_indev_get_state(indev) != LV_INDEV_STATE_PRESSED) continue;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        lv_label_set_text_fmt(coordinates, "x=%d  y=%d", (int)p.x, (int)p.y);
        lv_obj_update_layout(coordinates);
        int x = p.x + 20, y = p.y + 20;
        if (x + lv_obj_get_width(coordinates) > WS_WIDTH) x = p.x - lv_obj_get_width(coordinates) - 20;
        if (y + lv_obj_get_height(coordinates) > WS_HEIGHT) y = p.y - lv_obj_get_height(coordinates) - 20;
        lv_obj_set_pos(coordinates, x < 0 ? 0 : x, y < 0 ? 0 : y);
        lv_obj_set_pos(marker, p.x - 9, p.y - 9);
        lv_obj_set_hidden(marker, false);
        lv_obj_move_foreground(marker);
        lv_obj_move_foreground(coordinates);
        return;
    }
    lv_obj_set_hidden(marker, true);
}
static lv_obj_t *button(lv_obj_t *parent, int x, int y, int width, const char *text, lv_event_cb_t callback)
{
    lv_obj_t *obj = lv_button_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, 42);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, NULL);
    lv_obj_t *label = lv_label_create(obj);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return obj;
}
static void create_touch_cursor(void)
{
    marker = lv_obj_create(lv_layer_top());
    lv_obj_set_size(marker, 18, 18);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(marker, lv_color_hex(0xffc857), 0);
    lv_obj_set_style_border_width(marker, 2, 0);
    lv_obj_set_style_bg_opa(marker, LV_OPA_TRANSP, 0);
    lv_obj_set_clickable(marker, false);
    lv_obj_set_scrollable(marker, false);
    lv_obj_set_hidden(marker, true);
    coordinates = lv_label_create(lv_layer_top());
    lv_obj_set_pos(coordinates, WS_WIDTH - 195, 14);
    lv_label_set_text(coordinates, "Touch: x=-- y=--");
    lv_obj_set_style_text_color(coordinates, lv_color_hex(0xffc857), 0);
    lv_obj_set_style_bg_color(coordinates, lv_color_hex(0x101827), 0);
    lv_obj_set_style_bg_opa(coordinates, LV_OPA_COVER, 0);
    lv_obj_set_clickable(coordinates, false);
    lv_timer_create(track_touch, 20, NULL);
}

static const uint32_t echo_rates[] = WS_RS485_BAUD_RATES;
static lv_obj_t *echo_rate_buttons[sizeof(echo_rates) / sizeof(echo_rates[0])];
static lv_obj_t *echo_rate_label, *echo_status, *echo_counters, *echo_hex, *echo_ascii;
static void echo_rate_event(lv_event_t *event)
{
    uint32_t baud = (uintptr_t)lv_event_get_user_data(event);
    if (ws_rs485_baud_request(baud))
        lv_label_set_text(echo_status, "Rate change queued; waiting for the current burst to finish...");
    else lv_label_set_text(echo_status, "Rate change already pending. Stop peer TX and wait.");
}
static void echo_refresh(lv_timer_t *timer)
{
    (void)timer;
    ws_snapshot_t snapshot;
    ws_tests_snapshot(&snapshot);
    lv_label_set_text_fmt(echo_rate_label, "Active: %lu baud | 8 data bits | No parity | 1 stop bit",
        (unsigned long)snapshot.rs485_baud);
    lv_label_set_text(echo_status, snapshot.busy ? "Changing rate after the current burst; stop peer TX..." : snapshot.line[WS_RS485]);
    lv_label_set_text_fmt(echo_counters, "RX: %llu bytes     TX completed: %llu bytes     Errors: %lu",
        (unsigned long long)snapshot.echo_rx_bytes, (unsigned long long)snapshot.echo_tx_bytes,
        (unsigned long)snapshot.echo_errors);
    char hex[WS_ECHO_SAMPLE * 3 + 1] = {0}, ascii[WS_ECHO_SAMPLE + 1] = {0};
    for (size_t n = 0; n < snapshot.echo_sample_length && n < WS_ECHO_SAMPLE; ++n) {
        snprintf(hex + n * 3, sizeof(hex) - n * 3, "%02X ", snapshot.echo_sample[n]);
        ascii[n] = snapshot.echo_sample[n] >= 32 && snapshot.echo_sample[n] <= 126 ? snapshot.echo_sample[n] : '.';
    }
    lv_label_set_text_fmt(echo_hex, "Latest RX chunk (first 32 bytes), HEX:\n\n%s", snapshot.echo_sample_length ? hex : "Waiting for data...");
    lv_label_set_text_fmt(echo_ascii, "ASCII preview:\n\n%s", snapshot.echo_sample_length ? ascii : "-");
    for (unsigned n = 0; n < sizeof(echo_rates) / sizeof(echo_rates[0]); ++n) {
        lv_obj_set_style_bg_color(echo_rate_buttons[n], lv_color_hex(snapshot.rs485_baud == echo_rates[n] ? 0x167e88 : 0x243950), 0);
        if (snapshot.busy) lv_obj_add_state(echo_rate_buttons[n], LV_STATE_DISABLED);
        else lv_obj_remove_state(echo_rate_buttons[n], LV_STATE_DISABLED);
    }
}
static void create_echo_ui(bool touch_ready)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101827), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xeaf0f8), 0);
    lv_obj_set_scrollable(screen, false);
    lv_obj_t *heading = lv_label_create(screen);
    lv_obj_set_pos(heading, 24, 20);
    lv_label_set_text(heading, "ESP32-S3-Touch-LCD-5-LS / RS485 ECHO");
    lv_obj_t *instructions = lv_label_create(screen);
    lv_obj_set_pos(instructions, 24, 58);
    lv_label_set_text(instructions, "Received bytes are returned unchanged, including HEX 00 and CR/LF.\nStop peer transmission before changing the rate, then match the peer setting.");
    for (unsigned n = 0; n < sizeof(echo_rates) / sizeof(echo_rates[0]); ++n) {
        lv_obj_t *obj = lv_button_create(screen);
        echo_rate_buttons[n] = obj;
        lv_obj_set_pos(obj, 24 + n * 162, 115);
        lv_obj_set_size(obj, 150, 52);
        lv_obj_add_event_cb(obj, echo_rate_event, LV_EVENT_CLICKED, (void *)(uintptr_t)echo_rates[n]);
        lv_obj_t *label = lv_label_create(obj);
        lv_label_set_text_fmt(label, "%lu", (unsigned long)echo_rates[n]);
        lv_obj_center(label);
    }
    echo_rate_label = lv_label_create(screen);
    lv_obj_set_pos(echo_rate_label, 24, 194);
    echo_status = lv_label_create(screen);
    lv_obj_set_pos(echo_status, 24, 234);
    lv_obj_set_width(echo_status, WS_WIDTH - 48);
    lv_obj_set_style_text_color(echo_status, lv_color_hex(0xffc857), 0);
    echo_counters = lv_label_create(screen);
    lv_obj_set_pos(echo_counters, 24, 278);
    echo_hex = lv_label_create(screen);
    lv_obj_set_pos(echo_hex, 24, 326);
    lv_obj_set_width(echo_hex, WS_WIDTH - 48);
    echo_ascii = lv_label_create(screen);
    lv_obj_set_pos(echo_ascii, 24, 416);
    lv_obj_t *footer = lv_label_create(screen);
    lv_obj_set_pos(footer, 24, 520);
    lv_obj_set_width(footer, WS_WIDTH - 48);
    lv_label_set_text(footer, touch_ready ?
        "Send one burst (up to 4096 bytes), then wait for its echo. Peer auto-echo must be OFF.\nReply starts after 20 ms of receive silence. Default after restart: 115200 8N1." :
        "TOUCH INIT FAILED: echo works at the default rate, but screen rate selection is unavailable.");
    create_touch_cursor();
    lv_timer_create(echo_refresh, 150, NULL);
    echo_refresh(NULL);
}

void ws_ui_create(bool touch_ready)
{
    if (WS_RS485_ECHO_ONLY) {
        create_echo_ui(touch_ready);
        return;
    }
    /* Comprehensive UI; RS485-only mode returns above. */
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101827), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xeaf0f8), 0);
    lv_obj_t *brand = lv_label_create(screen);
    lv_label_set_text(brand, "WAVESHARE  /  ESP32-S3-Touch-LCD-5-LS");
    lv_obj_set_pos(brand, 20, 14);
    busy = lv_label_create(screen);
    lv_obj_align(busy, LV_ALIGN_TOP_RIGHT, -22, 14);
    for (unsigned n = 0; n < WS_TEST_COUNT; ++n) {
        lv_obj_t *button = lv_button_create(screen);
        lv_obj_set_pos(button, 16, 52 + n * 43);
        lv_obj_set_size(button, 156, 36);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x243950), 0);
        lv_obj_add_event_cb(button, select_page, LV_EVENT_CLICKED, (void *)(uintptr_t)n);
        lv_obj_t *label = lv_label_create(button);
        lv_label_set_text(label, names[n]);
        lv_obj_center(label);
    }
    title = lv_label_create(screen);
    lv_obj_set_pos(title, 196, 62);
    lv_label_set_text(title, names[0]);
    hint = lv_label_create(screen);
    lv_obj_set_pos(hint, 196, 98);
    lv_obj_set_width(hint, WS_WIDTH - 220);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_label_set_text(hint, help[0]);
    result = lv_label_create(screen);
    lv_obj_set_pos(result, 196, 180);
    lv_obj_set_width(result, WS_WIDTH - 220);
    lv_label_set_long_mode(result, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(result, 12, 0);
    run = lv_button_create(screen);
    lv_obj_set_pos(run, 196, 336);
    lv_obj_set_size(run, 180, 48);
    lv_obj_set_style_bg_color(run, lv_color_hex(0x167e88), 0);
    lv_obj_add_event_cb(run, run_test, LV_EVENT_CLICKED, NULL);
    lv_obj_t *run_label = lv_label_create(run);
    lv_label_set_text(run_label, "Run test / Refresh");
    lv_obj_center(run_label);
    rtc_set = lv_button_create(screen);
    lv_obj_set_pos(rtc_set, 396, 336);
    lv_obj_set_size(rtc_set, 180, 48);
    lv_obj_add_event_cb(rtc_set, open_rtc_dialog, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rtc_label = lv_label_create(rtc_set);
    lv_label_set_text(rtc_label, "Set RTC time");
    lv_obj_center(rtc_label);
    lv_obj_set_hidden(rtc_set, true);
    eth_speed = lv_button_create(screen);
    lv_obj_set_pos(eth_speed, 396, 336);
    lv_obj_set_size(eth_speed, 180, 48);
    lv_obj_add_event_cb(eth_speed, start_eth_speed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *speed_label = lv_label_create(eth_speed);
    lv_label_set_text(speed_label, "TCP speed test");
    lv_obj_center(speed_label);
    lv_obj_set_hidden(eth_speed, true);
    eth_stop = lv_button_create(screen);
    lv_obj_set_pos(eth_stop, 596, 336);
    lv_obj_set_size(eth_stop, 140, 48);
    lv_obj_add_event_cb(eth_stop, stop_eth_speed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *stop_label = lv_label_create(eth_stop);
    lv_label_set_text(stop_label, "Stop");
    lv_obj_center(stop_label);
    lv_obj_set_hidden(eth_stop, true);
    touch_program = lv_button_create(screen);
    lv_obj_set_pos(touch_program, 396, 416);
    lv_obj_set_size(touch_program, 210, 48);
    lv_obj_add_event_cb(touch_program, program_touch, LV_EVENT_CLICKED, NULL);
    lv_obj_t *touch_label = lv_label_create(touch_program);
    lv_label_set_text(touch_label, "Write 1024x600");
    lv_obj_center(touch_label);
    lv_obj_set_hidden(touch_program, true);
    for (unsigned n = 0; n < 2; ++n) {
        rs_rates[n] = lv_button_create(screen);
        lv_obj_set_pos(rs_rates[n], 196 + n * 200, 414);
        lv_obj_set_size(rs_rates[n], 180, 44);
        lv_obj_add_event_cb(rs_rates[n], change_rs_rate, LV_EVENT_CLICKED, (void *)(uintptr_t)n);
        lv_obj_t *label = lv_label_create(rs_rates[n]);
        lv_label_set_text_fmt(label, "%lu baud", (unsigned long)rs_bauds[n]);
        lv_obj_center(label);
        lv_obj_set_hidden(rs_rates[n], true);
    }
    rs_rate_label = lv_label_create(screen);
    lv_obj_set_pos(rs_rate_label, 196, 478);
    lv_obj_set_hidden(rs_rate_label, true);
    bars = lv_obj_create(screen);
    lv_obj_set_pos(bars, 196, 160);
    lv_obj_set_size(bars, WS_WIDTH - 220, 70);
    lv_obj_set_style_pad_all(bars, 0, 0);
    lv_obj_set_style_border_width(bars, 0, 0);
    lv_obj_set_style_radius(bars, 0, 0);
    lv_obj_set_scrollable(bars, false);
    const uint32_t colors[] = {0xff0000, 0x00ff00, 0x0000ff, 0xffffff, 0x000000};
    for (int n = 0; n < 5; ++n) {
        lv_obj_t *block = lv_obj_create(bars);
        lv_obj_set_pos(block, n * (WS_WIDTH - 220) / 5, 0);
        lv_obj_set_size(block, (WS_WIDTH - 220) / 5 + 1, 70);
        lv_obj_set_style_bg_color(block, lv_color_hex(colors[n]), 0);
        lv_obj_set_style_border_width(block, 0, 0);
        lv_obj_set_style_radius(block, 0, 0);
    }
    lv_obj_set_hidden(bars, true);
    button(screen, 16, 456, 156, "Auto summary", show_summary);
    lv_obj_t *footer = lv_label_create(screen);
    lv_obj_set_pos(footer, 196, WS_HEIGHT - 45);
    lv_obj_set_width(footer, WS_WIDTH - 220);
    lv_label_set_text(footer, touch_ready ? "Touch anywhere: coordinates follow your finger. Auto summary returns to results." :
        "TOUCH INIT FAILED - check GT911/reset. System results remain visible.");
    dashboard = lv_obj_create(screen);
    lv_obj_set_pos(dashboard, 0, 0);
    lv_obj_set_size(dashboard, WS_WIDTH, WS_HEIGHT);
    lv_obj_set_style_pad_all(dashboard, 0, 0);
    lv_obj_set_style_border_width(dashboard, 0, 0);
    lv_obj_set_style_radius(dashboard, 0, 0);
    lv_obj_set_style_bg_color(dashboard, lv_color_hex(0x101827), 0);
    lv_obj_set_style_text_color(dashboard, lv_color_hex(0xeaf0f8), 0);
    lv_obj_set_scrollable(dashboard, false);
    lv_obj_t *heading = lv_label_create(dashboard);
    lv_label_set_text(heading, "ESP32-S3-Touch-LCD-5-LS / AUTOMATIC TEST");
    lv_obj_set_pos(heading, 20, 15);
    summary = lv_label_create(dashboard);
    lv_obj_set_pos(summary, 20, 43);
    for (unsigned n = 0; n < WS_TOUCH; ++n) {
        lv_obj_t *card = lv_obj_create(dashboard);
        lv_obj_set_pos(card, 16 + (n % 2) * 504, 76 + (n / 2) * 110);
        lv_obj_set_size(card, 488, 102);
        lv_obj_set_style_pad_all(card, 10, 0);
        lv_obj_set_style_border_width(card, 0, 0);
        lv_obj_set_style_bg_color(card, lv_color_hex(0x1b2b40), 0);
        lv_obj_set_style_text_color(card, lv_color_hex(0xeaf0f8), 0);
        lv_obj_set_scrollable(card, false);
        test_status[n] = lv_label_create(card);
        lv_obj_set_pos(test_status[n], 0, 0);
        test_detail[n] = lv_label_create(card);
        lv_obj_set_pos(test_detail[n], 0, 24);
        lv_obj_set_width(test_detail[n], 468);
        lv_obj_set_height(test_detail[n], 60);
        lv_label_set_long_mode(test_detail[n], LV_LABEL_LONG_CLIP);
    }
    retest = button(dashboard, 20, 527, 180, "Retest all", run_all);
    button(dashboard, 216, 527, 180, "Tools / Details", show_tools);
    lv_obj_t *note = lv_label_create(dashboard);
    lv_obj_set_pos(note, 414, 530);
    lv_obj_set_width(note, 580);
    lv_label_set_text(note, touch_ready ? "Touch anywhere to see coordinates.\nBridge: transparent / 115200 8N1 / CAN 250k / ID 0x678" : "TOUCH INIT FAILED: check GT911 and reset.");
    create_touch_cursor();
    lv_timer_create(refresh, 200, NULL);
    refresh(NULL);
}
