#pragma once
#include <stdint.h>
#include <stddef.h>

typedef enum { MS_BOOT, MS_READY, MS_ERROR } ms_state;
typedef enum { NS_OFFLINE, NS_IDLE, NS_CONNECTED, NS_TIMEOUT } ns_state;

// All callbacks run serially. Copy data before returning. Avoid blocking.
void io_init(void);
void io_write_outputs(const uint8_t *data, size_t len);
void io_read_inputs(uint8_t *data, size_t len);
void io_set_status(ms_state ms, ns_state ns);
