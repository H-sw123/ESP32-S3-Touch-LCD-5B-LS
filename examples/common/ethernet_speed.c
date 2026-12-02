#include "ethernet_speed.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#if defined(ESP_PLATFORM) || defined(ARDUINO_ARCH_ESP32)
#include "lwip/sockets.h"
#include "esp_timer.h"
static uint64_t now_us(void) { return esp_timer_get_time(); }
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <time.h>
static uint64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
#endif

typedef struct {
    const ws_speed_config_t *config;
    ws_speed_result_t *result;
    uint64_t last_progress;
} session_t;
static uint64_t unpack(const uint8_t *p, unsigned n)
{
    uint64_t value = 0;
    while (n--) value = (value << 8) | *p++;
    return value;
}
static void pack(uint8_t *p, uint64_t value, unsigned n)
{
    while (n) { p[--n] = value & 255; value >>= 8; }
}
static ws_speed_error_t io_error(session_t *s)
{
    s->result->socket_error = errno;
    return WS_SPEED_IO;
}
static void progress(session_t *s, ws_speed_phase_t phase, uint32_t bytes, uint32_t total)
{
    if (s->config->progress && (!bytes || bytes == total || now_us() - s->last_progress >= 1000000)) {
        s->last_progress = now_us();
        s->config->progress(s->config->context, phase, bytes, total);
    }
}
static ws_speed_error_t ready(session_t *s, int fd, bool writing, uint64_t deadline)
{
    for (;;) {
        if (s->config->cancelled && s->config->cancelled(s->config->context)) return WS_SPEED_CANCELLED;
        uint64_t now = now_us();
        if (now >= deadline) return WS_SPEED_TIMEOUT;
        uint64_t wait = deadline - now;
        if (wait > 100000) wait = 100000;
        struct timeval timeout = {.tv_sec = 0, .tv_usec = (long)wait};
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        int n = select(fd + 1, writing ? NULL : &fds, writing ? &fds : NULL, NULL, &timeout);
        if (n > 0) return WS_SPEED_OK;
        if (n < 0 && errno != EINTR) return io_error(s);
    }
}
static ws_speed_error_t transfer(session_t *s, int fd, uint8_t *data, size_t length,
                                bool writing, uint64_t phase_end)
{
    uint64_t idle_end = now_us() + (uint64_t)s->config->idle_ms * 1000;
    size_t offset = 0;
    while (offset < length) {
        ws_speed_error_t ret = ready(s, fd, writing, idle_end < phase_end ? idle_end : phase_end);
        if (ret != WS_SPEED_OK) return ret;
        int flags = 0;
#ifdef MSG_NOSIGNAL
        flags = MSG_NOSIGNAL;
#endif
        ssize_t n = writing ? send(fd, data + offset, length - offset, flags) : recv(fd, data + offset, length - offset, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        if (n < 0) return io_error(s);
        if (!n) return WS_SPEED_IO;
        offset += n;
        idle_end = now_us() + (uint64_t)s->config->idle_ms * 1000;
    }
    return WS_SPEED_OK;
}
static ws_speed_error_t payload(session_t *s, int fd, uint32_t count, bool writing, uint64_t *elapsed)
{
    uint8_t buffer[4096];
    memset(buffer, 0x5a, sizeof(buffer));
    ws_speed_phase_t phase = writing ? WS_SPEED_TX : WS_SPEED_RX;
    progress(s, phase, 0, count);
    uint64_t start = now_us(), deadline = start + (uint64_t)s->config->phase_ms * 1000;
    for (uint32_t done = 0; done < count;) {
        size_t n = count - done < sizeof(buffer) ? count - done : sizeof(buffer);
        ws_speed_error_t ret = transfer(s, fd, buffer, n, writing, deadline);
        if (ret != WS_SPEED_OK) return ret;
        done += n;
        progress(s, phase, done, count);
    }
    *elapsed = now_us() - start;
    return *elapsed ? WS_SPEED_OK : WS_SPEED_PROTOCOL;
}
static ws_speed_error_t exchange(session_t *s, int fd)
{
    uint8_t header[16];
    ws_speed_error_t ret = transfer(s, fd, header, 8, false, now_us() + (uint64_t)s->config->idle_ms * 1000);
    if (ret != WS_SPEED_OK) return ret;
    uint32_t count = unpack(header + 4, 4);
    if (memcmp(header, "WST1", 4) || !count || count > WS_SPEED_MAX_BYTES) return WS_SPEED_PROTOCOL;
    ret = payload(s, fd, count, false, &s->result->board_rx_us);
    if (ret != WS_SPEED_OK) return ret;
    memcpy(header, "RXOK", 4);
    pack(header + 4, count, 4);
    pack(header + 8, s->result->board_rx_us, 8);
    ret = transfer(s, fd, header, sizeof(header), true, now_us() + (uint64_t)s->config->idle_ms * 1000);
    if (ret != WS_SPEED_OK) return ret;
    uint64_t sent_us;
    ret = payload(s, fd, count, true, &sent_us);
    if (ret != WS_SPEED_OK) return ret;
    ret = transfer(s, fd, header, sizeof(header), false, now_us() + (uint64_t)s->config->idle_ms * 1000);
    if (ret != WS_SPEED_OK) return ret;
    uint64_t received_us = unpack(header + 8, 8);
    if (memcmp(header, "RXOK", 4) || unpack(header + 4, 4) != count || !received_us ||
        received_us > (uint64_t)s->config->phase_ms * 1000) return WS_SPEED_PROTOCOL;
    ret = transfer(s, fd, (uint8_t *)"DONE", 4, true, now_us() + (uint64_t)s->config->idle_ms * 1000);
    if (ret == WS_SPEED_OK) { s->result->bytes = count; s->result->peer_rx_us = received_us; }
    return ret;
}
ws_speed_error_t ws_speed_run(const ws_speed_config_t *config, ws_speed_result_t *result)
{
    if (!config || !result) return WS_SPEED_PROTOCOL;
    memset(result, 0, sizeof(*result));
    if (!config->local_address || !config->port || !config->wait_ms || !config->idle_ms || !config->phase_ms)
        return WS_SPEED_PROTOCOL;
    session_t s = {.config = config, .result = result};
    int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP), peer = -1;
    if (listener < 0) return io_error(&s);
    int reuse = 1;
    ws_speed_error_t ret = WS_SPEED_OK;
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons(config->port), .sin_addr = {.s_addr = config->local_address}};
    if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0 ||
        fcntl(listener, F_SETFL, O_NONBLOCK) < 0 ||
        bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 || listen(listener, 1) < 0) {
        ret = io_error(&s);
        goto cleanup;
    }
    progress(&s, WS_SPEED_WAIT, 0, 0);
    ret = ready(&s, listener, false, now_us() + (uint64_t)config->wait_ms * 1000);
    if (ret != WS_SPEED_OK) goto cleanup;
    peer = accept(listener, NULL, NULL);
    if (peer < 0 || fcntl(peer, F_SETFL, O_NONBLOCK) < 0) { ret = io_error(&s); goto cleanup; }
    ret = exchange(&s, peer);
cleanup:
    if (peer >= 0) close(peer);
    close(listener);
    return ret;
}
const char *ws_speed_error_name(ws_speed_error_t error)
{
    switch (error) {
        case WS_SPEED_OK: return "OK";
        case WS_SPEED_CANCELLED: return "Cancelled or Ethernet link lost";
        case WS_SPEED_TIMEOUT: return "Timed out waiting for peer/data";
        case WS_SPEED_IO: return "Socket/connection error";
        default: return "Invalid test protocol or byte count";
    }
}
