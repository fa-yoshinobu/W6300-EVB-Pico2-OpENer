#include <stdbool.h>
#include <string.h>
#include "devicedata.h"
#include "io_hal.h"
#include "io_platform.h"
#include "virtual_io.h"

_Static_assert(OUTPUT_SIZE == 8 && INPUT_SIZE == 16, "Update virtual I/O layout");
static uint8_t echo[OUTPUT_SIZE];
static bool received;
static uint32_t count;
static int16_t temperature = INT16_MIN;
static int64_t next_sample;
static uint8_t forced[INPUT_SIZE];
static uint16_t forced_mask;
static int last_ns = -1;

void io_init(void) {
    platform_init();
}

void io_write_outputs(const uint8_t *data, size_t len) {
    if (!data || len != sizeof echo) return;
    // Only this callback writes echo, so the comparison needs no lock.
    if (received && !memcmp(echo, data, len)) return;
    received = true;
    platform_lock();
    memcpy(echo, data, len);
    platform_unlock();
    platform_output(echo);
}

static void put16(uint8_t *p, uint16_t x) {
    p[0] = x;
    p[1] = x >> 8;
}

static void compose_inputs(uint8_t *data) {
    int64_t us = platform_time_us();
    if (us >= next_sample) {
        float c;
        bool valid = platform_temperature(&c);
        float scaled = valid ? c * 10.0f : 0.0f;
        temperature = valid
                    ? (int16_t)(scaled + (scaled >= 0.0f ? 0.5f : -0.5f)) : INT16_MIN;
        next_sample = us + 1000000;
    }
    memcpy(data, echo, sizeof echo);
    put16(data + 8, count);
    put16(data + 10, count >> 16);
    put16(data + 12, temperature);
    put16(data + 14, us / 1000000);
    for (size_t i = 0; i < INPUT_SIZE; ++i) {
        if (forced_mask & (1u << i)) data[i] = forced[i];
    }
}

void io_read_inputs(uint8_t *data, size_t len) {
    if (!data || len != INPUT_SIZE) return;
    platform_lock();
    ++count;
    compose_inputs(data);
    platform_unlock();
}

void virtual_io_snapshot(virtual_io_state *state) {
    platform_lock();
    compose_inputs(state->inputs);
    memcpy(state->outputs, echo, sizeof echo);
    state->forced = forced_mask;
    state->network = last_ns;
    platform_unlock();
}

static bool in_range(size_t offset, size_t len) {
    return len && offset < INPUT_SIZE && len <= INPUT_SIZE - offset;
}

bool virtual_io_force(size_t offset, const uint8_t *data, size_t len) {
    if (!data || !in_range(offset, len)) return false;
    platform_lock();
    memcpy(forced + offset, data, len);
    forced_mask |= ((1u << len) - 1) << offset;
    platform_unlock();
    return true;
}

bool virtual_io_release(size_t offset, size_t len) {
    if (!in_range(offset, len)) return false;
    platform_lock();
    forced_mask &= ~(((1u << len) - 1) << offset);
    platform_unlock();
    return true;
}

void io_set_status(ms_state ms, ns_state ns) {
    static const char *const module[] = {"boot", "ready", "error"};
    static const char *const network[] = {"offline", "idle", "connected", "timeout"};
    static int last_ms = -1;
    if (last_ms != (int)ms || last_ns != (int)ns) {
        platform_status(module[ms], network[ns]);
        last_ms = ms;
        last_ns = ns;
    }
}
