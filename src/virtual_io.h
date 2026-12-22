#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "devicedata.h"

typedef struct {
    uint8_t inputs[INPUT_SIZE];
    uint8_t outputs[OUTPUT_SIZE];
    uint16_t forced; // Bit n set: input byte n holds a forced value.
    int network;     // ns_state, or -1 before the first status report.
} virtual_io_state;

// Safe to call from a thread other than the OpENer thread.
void virtual_io_snapshot(virtual_io_state *state);
bool virtual_io_force(size_t offset, const uint8_t *data, size_t len);
bool virtual_io_release(size_t offset, size_t len);
