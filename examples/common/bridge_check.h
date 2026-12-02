#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Transparent converter contract: eight payload bytes, no serial ID/header. */
#define WS_BRIDGE_ID 0x678
#define WS_BRIDGE_BYTES 8
typedef struct { size_t count; bool mismatch; } ws_bridge_stream_t;

static inline void ws_bridge_payload(uint32_t nonce, bool reverse, uint8_t out[WS_BRIDGE_BYTES])
{
    static const char hex[] = "0123456789ABCDEF";
    out[0] = reverse ? 'R' : 'C';
    for (unsigned n = 1; n < WS_BRIDGE_BYTES; ++n)
        out[n] = hex[(nonce >> ((7 - n) * 4)) & 15];
}
static inline void ws_bridge_feed(ws_bridge_stream_t *stream, const uint8_t expected[WS_BRIDGE_BYTES],
                                  const uint8_t *bytes, size_t count)
{
    for (size_t n = 0; n < count; ++n) {
        if (stream->count >= WS_BRIDGE_BYTES || bytes[n] != expected[stream->count]) stream->mismatch = true;
        if (stream->count <= WS_BRIDGE_BYTES) ++stream->count;
    }
}
static inline bool ws_bridge_serial_ok(const ws_bridge_stream_t *stream)
{
    return !stream->mismatch && stream->count == WS_BRIDGE_BYTES;
}
/* NULL means a verified frame; the reason also drives the visible diagnosis. */
static inline const char *ws_bridge_can_error(uint32_t id, bool extended, bool rtr, size_t length,
                                             const uint8_t *bytes, const uint8_t expected[WS_BRIDGE_BYTES])
{
    if (extended || rtr) return "FRAME TYPE";
    if (id != WS_BRIDGE_ID) return "ID";
    if (length != WS_BRIDGE_BYTES) return "LENGTH";
    if (memcmp(bytes, expected, WS_BRIDGE_BYTES)) return "DATA";
    return NULL;
}
static inline bool ws_bridge_can_ok(uint32_t id, bool extended, bool rtr, size_t length,
                                    const uint8_t *bytes, const uint8_t expected[WS_BRIDGE_BYTES])
{
    return ws_bridge_can_error(id, extended, rtr, length, bytes, expected) == NULL;
}
