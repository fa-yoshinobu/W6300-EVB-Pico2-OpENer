#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "io_hal.h"
#include "io_platform.h"
#include "virtual_io.h"

static int samples, changes, states, locks;
static int64_t us = 65535000000LL;
void platform_init(void) {}
void platform_lock(void) { assert(!locks++); }
void platform_unlock(void) { assert(!--locks); }
int64_t platform_time_us(void) { return us; }
bool platform_temperature(float *c) { *c = -12.3f; return ++samples == 1; }
void platform_output(const uint8_t *p) { ++changes; }
void platform_status(const char *ms, const char *ns) { ++states; }

int main(void) {
    uint8_t out[] = {1,2,3,4,5,6,7,8}, in[16] = {0};
    io_init();
    io_write_outputs(out, 7);
    io_write_outputs(out, 8);
    io_write_outputs(out, 8);
    assert(changes == 1);
    io_set_status(MS_READY, NS_CONNECTED);
    io_set_status(MS_READY, NS_CONNECTED);
    io_set_status(MS_READY, NS_TIMEOUT);
    assert(states == 2);
    io_read_inputs(in, 15);
    assert(samples == 0);
    io_read_inputs(in, sizeof in);
    const uint8_t expected[] = {1,2,3,4,5,6,7,8,1,0,0,0,0x85,0xff,0xff,0xff};
    assert(!memcmp(in, expected, sizeof in));
    out[0] = 0xfe;
    io_write_outputs(out, 8);
    for (int i = 1; i < 65536; ++i) io_read_inputs(in, sizeof in);
    assert(in[0] == 0xfe && changes == 2 && samples == 1);
    assert(!in[8] && !in[9] && in[10] == 1 && !in[11]);
    us += 1000000;
    io_read_inputs(in, sizeof in);
    assert(samples == 2 && !in[12] && in[13] == 0x80 && !in[14] && !in[15]);

    virtual_io_state state;
    virtual_io_snapshot(&state);
    assert(!memcmp(state.inputs, in, sizeof in) && !memcmp(state.outputs, out, sizeof out));
    assert(!state.forced && state.network == NS_TIMEOUT);
    const uint8_t values[] = {0xaa, 0xbb, 0xcc};
    assert(!virtual_io_force(14, values, 3) && !virtual_io_force(16, values, 1));
    assert(!virtual_io_force(0, values, 0) && !virtual_io_force((size_t)-1, values, 2));
    assert(virtual_io_force(7, values, 3));
    virtual_io_snapshot(&state);
    assert(state.forced == 0x0380 && !memcmp(state.inputs + 7, values, 3));
    assert(state.outputs[7] == 8);
    io_read_inputs(in, sizeof in);
    assert(in[7] == 0xaa && in[8] == 0xbb && in[9] == 0xcc && in[10] == 1);
    assert(!virtual_io_release(15, 2) && virtual_io_release(8, 2));
    io_read_inputs(in, sizeof in);
    assert(in[7] == 0xaa && in[8] == 3 && !in[9]);
    assert(virtual_io_force(0, in, 16) && virtual_io_release(0, 16));
    virtual_io_snapshot(&state);
    assert(!state.forced && state.inputs[7] == 8 && !locks);
    puts("virtual I/O OK");
}
