#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "w6300_frame.h"

struct trace {
    unsigned lanes;
    unsigned events;
    unsigned clocks;
    unsigned fail_at;
    bool selected;
    bool write;
};

static int select_bus(void *ctx, bool active)
{
    struct trace *t = ctx;
    assert(t->selected != active);
    t->selected = active;
    ++t->events;
    return t->events == t->fail_at ? -ETIMEDOUT : 0;
}

static int send_bus(void *ctx, unsigned lanes, const uint8_t *bytes, size_t len)
{
    struct trace *t = ctx;
    assert(t->selected);
    ++t->events;
    switch (t->events) {
    case 2:
        assert(lanes == 1 && len == 1);
        const uint8_t mode_bits[] = {0, 0, 0x40, 0, 0x80};
        assert(bytes[0] == (mode_bits[t->lanes] | (t->write ? 0x20 : 0) | 0x03));
        break;
    case 3:
        assert(lanes == t->lanes && len == (t->write ? 3 : 2));
        assert(bytes[0] == 0x98 && bytes[1] == 0x76);
        if (t->write) assert(bytes[2] == 0);
        break;
    case 4:
        assert(t->write && lanes == t->lanes && len == 3);
        assert(bytes[0] == 0x81 && bytes[1] == 0x5a && bytes[2] == 0xff);
        break;
    default:
        assert(false);
    }
    t->clocks += len * 8 / lanes;
    return t->events == t->fail_at ? -ETIMEDOUT : 0;
}

static int receive_bus(void *ctx, unsigned lanes, uint8_t *bytes, size_t len)
{
    struct trace *t = ctx;
    assert(t->selected && !t->write && t->events == 3 && lanes == t->lanes && len == 3);
    ++t->events;
    t->clocks += (len + 1) * 8 / lanes;
    memcpy(bytes, (uint8_t[]){0x61, 0x00, 0xff}, len);
    return t->events == t->fail_at ? -ETIMEDOUT : 0;
}

int main(void)
{
    const struct w6300_bus_ops ops = {select_bus, send_bus, receive_bus};
    for (unsigned lanes = 1; lanes <= 4; lanes *= 2) {
        for (unsigned write = 0; write <= 1; ++write) {
            uint8_t header[] = {write ? 0x23 : 0x03, 0x98, 0x76, 0};
            const uint8_t tx[] = {0x81, 0x5a, 0xff};
            uint8_t rx[3] = {0};
            for (unsigned fault = 0; fault <= 5; ++fault) {
                struct trace t = {.lanes = lanes, .fail_at = fault, .write = write};
                int rc = w6300_exchange(&ops, &t, lanes, header,
                                       write ? tx : NULL, write ? NULL : rx, sizeof rx);
                assert(!t.selected && rc == (fault ? -ETIMEDOUT : 0));
                if (fault == 0) {
                    assert(t.events == 5 && t.clocks == 8 + 48 / lanes);
                    if (!write) assert(!memcmp(rx, (uint8_t[]){0x61, 0, 0xff}, 3));
                }
            }
            struct trace t = {0};
            assert(w6300_exchange(&ops, &t, 3, header, tx, rx, 3) == -EINVAL);
            assert(w6300_exchange(&ops, &t, lanes, header, tx, rx, 3) == -EINVAL);
            assert(w6300_exchange(&ops, &t, lanes, header, NULL, NULL, 0) == -EINVAL);
            header[0] |= 0xc0;
            assert(w6300_exchange(&ops, &t, lanes, header,
                                 write ? tx : NULL, write ? NULL : rx, 3) == -EINVAL);
            assert(t.events == 0);
        }
    }
    puts("W6300 Single/Dual/Quad frame and CS recovery OK");
}
