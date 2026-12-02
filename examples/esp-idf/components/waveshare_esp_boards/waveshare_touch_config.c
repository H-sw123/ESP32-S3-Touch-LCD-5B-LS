#include "waveshare_touch_config.h"
#include "waveshare_hw.h"
#include <string.h>
#include <stdio.h>

/* GT911 configuration protocol, matching the supplied TOUCH/send_fw reference.
 * Keep the controller's own electrode/timing/orientation settings. */
enum { CONFIG_REG = 0x8047, PRODUCT_REG = 0x8140, CONFIG_SIZE = 186, CHECKSUM = 184, FRESH = 185 };
static uint16_t le16(const uint8_t *p) { return p[0] | ((uint16_t)p[1] << 8); }
static bool checksum_valid(const uint8_t *config)
{
    uint8_t sum = 0;
    for (unsigned n = 0; n <= CHECKSUM; ++n) sum += config[n];
    return sum == 0;
}

static uint16_t coordinate_width, coordinate_height;

void ws_touch_map_invalidate(void)
{
    coordinate_width = coordinate_height = 0;
}

static void select_coordinate_range(const uint8_t *config)
{
    uint16_t width = le16(config + 1), height = le16(config + 3);
    ws_touch_map_invalidate();
    if ((width == 800 && height == 480) || (width == WS_WIDTH && height == WS_HEIGHT)) {
        coordinate_width = width;
        coordinate_height = height;
    }
}

esp_err_t ws_touch_map_prepare(const ws_touch_config_io_t *io)
{
    if (coordinate_width) return ESP_OK;
    ws_touch_config_status_t status;
    esp_err_t ret = ws_touch_configure(io, false, &status);
    if (ret != ESP_OK) return ret;
    return coordinate_width ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
}

static uint16_t map_axis(uint16_t value, uint16_t source, uint16_t target)
{
    if (value >= source) value = source - 1;
    return ((uint32_t)value * (target - 1) + (source - 1) / 2) / (source - 1);
}

esp_err_t ws_touch_map_point(uint16_t *x, uint16_t *y)
{
    if (!x || !y) return ESP_ERR_INVALID_ARG;
    if (!coordinate_width) return ESP_ERR_INVALID_STATE;
    *x = map_axis(*x, coordinate_width, WS_WIDTH);
    *y = map_axis(*y, coordinate_height, WS_HEIGHT);
    return ESP_OK;
}

static void dump_bytes(uint16_t reg, const uint8_t *bytes, size_t length,
                       ws_touch_print_t print, void *context)
{
    for (size_t offset = 0; offset < length; offset += 16) {
        char line[64];
        size_t used = (size_t)snprintf(line, sizeof(line), "0x%04X:", (unsigned)(reg + offset));
        size_t count = length - offset < 16 ? length - offset : 16;
        for (size_t n = 0; n < count; ++n)
            used += (size_t)snprintf(line + used, sizeof(line) - used, " %02X", bytes[offset + n]);
        print(context, line);
    }
}

esp_err_t ws_touch_dump(const ws_touch_config_io_t *io, ws_touch_print_t print, void *print_context)
{
    if (!io || !io->read || !print) return ESP_ERR_INVALID_ARG;
    ws_touch_map_invalidate();
    uint8_t id[6], config[CONFIG_SIZE];
    char line[160];
    print(print_context, "BEGIN GT911 read-only snapshot (configuration, not executable firmware)");
    esp_err_t ret = io->read(io->context, PRODUCT_REG, id, sizeof(id));
    if (ret != ESP_OK) {
        snprintf(line, sizeof(line), "ID read at 0x%04X failed: 0x%X; no data dumped", PRODUCT_REG, (unsigned)ret);
        print(print_context, line);
        goto done;
    }
    dump_bytes(PRODUCT_REG, id, sizeof(id), print, print_context);
    if (memcmp(id, "911", 3) || (id[3] != 0 && id[3] != '0')) {
        print(print_context, "Unsupported product ID; configuration read skipped");
        ret = ESP_ERR_NOT_SUPPORTED;
        goto done;
    }
    snprintf(line, sizeof(line), "Product ID=%.4s | firmware=0x%04X | I2C 7-bit=0x%02X",
             (const char *)id, (unsigned)le16(id + 4), WS_TOUCH_ADDRESS);
    print(print_context, line);
    ret = io->read(io->context, CONFIG_REG, config, sizeof(config));
    if (ret != ESP_OK) {
        snprintf(line, sizeof(line), "Configuration read at 0x%04X failed: 0x%X; no configuration bytes dumped",
                 CONFIG_REG, (unsigned)ret);
        print(print_context, line);
        goto done;
    }
    print(print_context, "Configuration 0x8047..0x8100 inclusive, 186 bytes:");
    dump_bytes(CONFIG_REG, config, sizeof(config), print, print_context);
    snprintf(line, sizeof(line), "Config version=0x%02X | resolution=%ux%u | checksum=0x%02X (%s) | Fresh=0x%02X",
             config[0], (unsigned)le16(config + 1), (unsigned)le16(config + 3),
             config[CHECKSUM], checksum_valid(config) ? "OK" : "BAD", config[FRESH]);
    print(print_context, line);
    if (!checksum_valid(config)) ret = ESP_ERR_INVALID_CRC;
    else if (config[FRESH] == 1) ret = ESP_ERR_INVALID_STATE;
    else if (config[FRESH] != 0) ret = ESP_ERR_INVALID_RESPONSE;
    else {
        select_coordinate_range(config);
        snprintf(line, sizeof(line), "Touch coordinates: %ux%u -> %ux%u (%s)",
                 (unsigned)le16(config + 1), (unsigned)le16(config + 3), WS_WIDTH, WS_HEIGHT,
                 coordinate_width ? "software mapping; no writes" : "unsupported; input withheld");
        print(print_context, line);
    }
done:
    print(print_context, ret == ESP_OK ? "END GT911 snapshot: OK; no writes performed"
                                     : "END GT911 snapshot: failed or not settled; no writes performed");
    return ret;
}

static esp_err_t read_config(const ws_touch_config_io_t *io, uint8_t *config)
{
    for (unsigned n = 0; n < 20; ++n) {
        esp_err_t ret = io->read(io->context, CONFIG_REG, config, CONFIG_SIZE);
        if (ret != ESP_OK) return ret;
        if (!config[FRESH]) return checksum_valid(config) ? ESP_OK : ESP_ERR_INVALID_CRC;
        if (config[FRESH] != 1) return ESP_ERR_INVALID_RESPONSE;
        io->delay_ms(20);
    }
    return ESP_ERR_TIMEOUT;
}
esp_err_t ws_touch_configure(const ws_touch_config_io_t *io, bool apply, ws_touch_config_status_t *status)
{
    if (!io || !io->read || (apply && !io->write) || !io->delay_ms || !status) return ESP_ERR_INVALID_ARG;
    ws_touch_map_invalidate();
    memset(status, 0, sizeof(*status));
    uint8_t id[6], original[CONFIG_SIZE], updated[CONFIG_SIZE], readback[CONFIG_SIZE];
    esp_err_t ret = io->read(io->context, PRODUCT_REG, id, sizeof(id));
    if (ret != ESP_OK) return ret;
    if (memcmp(id, "911", 3) || (id[3] != 0 && id[3] != '0')) return ESP_ERR_NOT_SUPPORTED;
    ret = read_config(io, original);
    if (ret != ESP_OK) return ret;
    status->firmware = le16(id + 4);
    status->version = original[0];
    status->before_width = status->width = le16(original + 1);
    status->before_height = status->height = le16(original + 3);
    if (!status->width || !status->height) return ESP_ERR_INVALID_RESPONSE;
    select_coordinate_range(original);
    if (!apply || (status->width == WS_WIDTH && status->height == WS_HEIGHT)) return ESP_OK;
    /* This product conversion is specifically from the supplied 800x480 panel. */
    if (status->width != 800 || status->height != 480) return ESP_ERR_NOT_SUPPORTED;
    memcpy(updated, original, sizeof(updated));
    updated[0] = 0x5B;
    updated[1] = WS_WIDTH & 0xff;
    updated[2] = WS_WIDTH >> 8;
    updated[3] = WS_HEIGHT & 0xff;
    updated[4] = WS_HEIGHT >> 8;
    uint8_t sum = 0;
    for (unsigned n = 0; n < CHECKSUM; ++n) sum += updated[n];
    updated[CHECKSUM] = (uint8_t)(0 - sum);
    updated[FRESH] = 1;
    /* Even a failed write may have reached the controller. Require a fresh
     * validated read before forwarding any further coordinates. */
    ws_touch_map_invalidate();
    ret = io->write(io->context, CONFIG_REG, updated, sizeof(updated));
    if (ret != ESP_OK) return ret; /* An uncertain write must never be reported as success. */
    io->delay_ms(100);
    ret = read_config(io, readback);
    if (ret != ESP_OK) return ret;
    status->width = le16(readback + 1);
    status->height = le16(readback + 3);
    status->version = readback[0];
    select_coordinate_range(readback);
    /* Fresh is consumed by the controller; all other bytes must match. */
    if (memcmp(updated, readback, FRESH)) return ESP_ERR_INVALID_RESPONSE;
    status->changed = true;
    return ESP_OK;
}

esp_err_t ws_touch_startup(const ws_touch_config_io_t *io, ws_touch_print_t print, void *print_context)
{
    if (!io || !io->read || !io->write || !io->delay_ms || !print) return ESP_ERR_INVALID_ARG;
    /* Preserve the original raw snapshot before any possible modification. */
    esp_err_t ret = ws_touch_dump(io, print, print_context);
    const char *stage = "original snapshot";
    ws_touch_config_status_t status;
    char line[192];
    if (ret != ESP_OK) goto failed;
    stage = "profile check";
    ret = ws_touch_configure(io, false, &status);
    if (ret != ESP_OK) goto failed;
    if (status.width == WS_WIDTH && status.height == WS_HEIGHT) {
        print(print_context, "GT911 startup: already 1024x600; no write needed");
        return ESP_OK;
    }
    if (status.width != 800 || status.height != 480) {
        ret = ESP_ERR_NOT_SUPPORTED;
        goto failed;
    }
    print(print_context, "GT911 startup: detected 800x480; writing 1024x600 configuration (version 0x5B)...");
    stage = "configuration update/readback";
    ret = ws_touch_configure(io, true, &status);
    if (ret != ESP_OK) goto failed;
    snprintf(line, sizeof(line), "GT911 startup: %ux%u verified; config=0x%02X; %s",
             status.width, status.height, status.version,
             status.changed ? "full readback matched" : "already matching; write skipped");
    print(print_context, line);
    return ESP_OK;
failed:
    snprintf(line, sizeof(line), "GT911 startup: %s failed (0x%X); update NOT verified; no automatic retry",
             stage, (unsigned)ret);
    print(print_context, line);
    return ret;
}
