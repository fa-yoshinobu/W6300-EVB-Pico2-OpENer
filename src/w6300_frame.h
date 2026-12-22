#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { W6300_HEADER_SIZE = 4, W6300_WRITE_BIT = 0x20, W6300_MODE_MASK = 0xc0 };

struct w6300_bus_ops {
    int (*select)(void *ctx, bool active);
    int (*send)(void *ctx, unsigned lanes, const uint8_t *bytes, size_t len);
    int (*receive)(void *ctx, unsigned lanes, uint8_t *bytes, size_t len);
};

/* Receive clocks and discards the dummy byte before storing len data bytes. */
int w6300_exchange(const struct w6300_bus_ops *ops, void *ctx, unsigned lanes,
                   const uint8_t header[W6300_HEADER_SIZE], const uint8_t *tx,
                   uint8_t *rx, size_t len);
