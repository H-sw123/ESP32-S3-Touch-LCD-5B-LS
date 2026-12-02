#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { WS_SPEED_PORT = 3333, WS_SPEED_MAX_BYTES = 32 * 1024 * 1024 };
typedef enum { WS_SPEED_WAIT, WS_SPEED_RX, WS_SPEED_TX } ws_speed_phase_t;
typedef enum { WS_SPEED_OK, WS_SPEED_CANCELLED, WS_SPEED_TIMEOUT, WS_SPEED_IO, WS_SPEED_PROTOCOL } ws_speed_error_t;
typedef struct {
    uint32_t local_address; /* IPv4 in network byte order: bind only Ethernet. */
    uint16_t port;
    uint32_t wait_ms, idle_ms, phase_ms;
    bool (*cancelled)(void *context);
    void (*progress)(void *context, ws_speed_phase_t phase, uint32_t bytes, uint32_t total);
    void *context;
} ws_speed_config_t;
typedef struct { uint32_t bytes; uint64_t board_rx_us, peer_rx_us; int socket_error; } ws_speed_result_t;
/* One connection, sequential PC->board and board->PC TCP payload transfers.
 * The peer must confirm received byte count and duration before success. */
ws_speed_error_t ws_speed_run(const ws_speed_config_t *config, ws_speed_result_t *result);
const char *ws_speed_error_name(ws_speed_error_t error);
#ifdef __cplusplus
}
#endif
