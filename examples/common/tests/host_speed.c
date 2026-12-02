#include "ethernet_speed.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static uint64_t start_ms;
static unsigned cancel_ms;
static uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static bool cancelled(void *context)
{
    (void)context;
    return cancel_ms && now_ms() - start_ms >= cancel_ms;
}
static void progress(void *context, ws_speed_phase_t phase, uint32_t bytes, uint32_t total)
{
    (void)context; (void)bytes; (void)total;
    if (phase == WS_SPEED_WAIT) { puts("READY"); fflush(stdout); }
}
int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    start_ms = now_ms();
    cancel_ms = atoi(argv[3]);
    ws_speed_config_t config = {.local_address = inet_addr("127.0.0.1"), .port = atoi(argv[1]),
        .wait_ms = 1000, .idle_ms = 500, .phase_ms = atoi(argv[2]),
        .cancelled = cancelled, .progress = progress};
    ws_speed_result_t result;
    ws_speed_error_t ret = ws_speed_run(&config, &result);
    printf("%d %u %llu %llu\n", ret, result.bytes,
        (unsigned long long)result.board_rx_us, (unsigned long long)result.peer_rx_us);
    return 0;
}
