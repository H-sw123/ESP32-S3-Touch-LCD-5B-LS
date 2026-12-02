#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define WS_ECHO_CAPACITY 4096
#define WS_ECHO_SAMPLE 32
typedef enum { WS_ECHO_IDLE, WS_ECHO_RECEIVING, WS_ECHO_SENT,
    WS_ECHO_READ_ERROR, WS_ECHO_OVERFLOW, WS_ECHO_WRITE_ERROR, WS_ECHO_DRAIN_ERROR } ws_echo_result_t;
typedef struct {
    uint8_t pending[WS_ECHO_CAPACITY], sample[WS_ECHO_SAMPLE];
    size_t length, sample_length;
    uint64_t rx_bytes, tx_bytes;
    uint32_t errors;
    bool overflow, discard;
} ws_echo_t;
typedef struct {
    void *context;
    /* read returns 0 only after a quiet receive interval, <0 on error. */
    int (*read)(void *context, uint8_t *bytes, size_t length);
    int (*write)(void *context, const uint8_t *bytes, size_t length);
    bool (*drain)(void *context, size_t length);
} ws_echo_io_t;

/* A complete quiet-delimited burst is echoed once, without protocol changes.
 * Oversized bursts are rejected as a whole; never transmit over an active peer. */
static inline ws_echo_result_t ws_echo_poll(ws_echo_t *state, const ws_echo_io_t *io)
{
    uint8_t bytes[256];
    int count = io->read(io->context, bytes, sizeof(bytes));
    if (count < 0 || count > (int)sizeof(bytes)) {
        state->length = 0;
        state->overflow = false;
        state->discard = true;
        ++state->errors;
        return WS_ECHO_READ_ERROR;
    }
    if (count > 0) {
        state->rx_bytes += count;
        state->sample_length = (size_t)count < sizeof(state->sample) ? (size_t)count : sizeof(state->sample);
        memcpy(state->sample, bytes, state->sample_length);
        if (state->discard) return WS_ECHO_RECEIVING;
        if (!state->overflow && (size_t)count <= sizeof(state->pending) - state->length) {
            memcpy(state->pending + state->length, bytes, count);
            state->length += count;
        } else state->overflow = true;
        return WS_ECHO_RECEIVING;
    }
    if (state->discard) {
        state->discard = false;
        return WS_ECHO_IDLE;
    }
    if (state->overflow) {
        state->length = 0;
        state->overflow = false;
        ++state->errors;
        return WS_ECHO_OVERFLOW;
    }
    if (!state->length) return WS_ECHO_IDLE;
    size_t length = state->length, sent = 0;
    state->length = 0;
    while (sent < length) {
        int written = io->write(io->context, state->pending + sent, length - sent);
        if (written <= 0 || (size_t)written > length - sent) {
            /* Do not retry this burst: a failed write may have sent a prefix. */
            if (sent && io->drain(io->context, sent)) state->tx_bytes += sent;
            ++state->errors;
            return WS_ECHO_WRITE_ERROR;
        }
        sent += written;
    }
    if (!io->drain(io->context, length)) {
        ++state->errors;
        return WS_ECHO_DRAIN_ERROR;
    }
    state->tx_bytes += length;
    return WS_ECHO_SENT;
}
