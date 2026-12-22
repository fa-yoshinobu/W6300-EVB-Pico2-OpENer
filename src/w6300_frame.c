#include <errno.h>
#include "w6300_frame.h"

int w6300_exchange(const struct w6300_bus_ops *ops, void *ctx, unsigned lanes,
                   const uint8_t header[W6300_HEADER_SIZE], const uint8_t *tx,
                   uint8_t *rx, size_t len)
{
    unsigned mode;
    switch (lanes) {
    case 1: mode = 0; break;
    case 2: mode = 1; break;
    case 4: mode = 2; break;
    default: return -EINVAL;
    }
    const bool write = (header[0] & W6300_WRITE_BIT) != 0;
    if (!len || (header[0] & W6300_MODE_MASK) ||
        (write ? (!tx || rx) : (!rx || tx))) return -EINVAL;

    const uint8_t instruction = header[0] | (mode << 6);
    int rc = ops->select(ctx, true);
    if (rc == 0) rc = ops->send(ctx, 1, &instruction, 1);
    if (rc == 0) rc = ops->send(ctx, lanes, header + 1, write ? 3 : 2);
    if (rc == 0) {
        // A read uses high-impedance dummy clocks for bus turnaround.
        rc = write ? ops->send(ctx, lanes, tx, len) : ops->receive(ctx, lanes, rx, len);
    }
    int release = ops->select(ctx, false);
    return rc == 0 ? release : rc;
}
