#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { EIP_MAX_CONNECTIONS = 14, EIP_MAX_EVENTS = 32 };

typedef struct {
    uint8_t type, state, transport_class, multiplier;
    bool multicast;
    uint32_t ip; // Network byte order.
    uint16_t vendor, serial, consumed_instance, produced_instance;
    uint32_t originator_serial, o_to_t_id, t_to_o_id, o_to_t_rpi, t_to_o_rpi;
    uint32_t received_sequence, sent_sequence, watchdog_ms;
} eip_connection;

typedef enum { EIP_REPLY, EIP_IO_OPENED, EIP_IO_TIMED_OUT, EIP_IO_CLOSED } eip_event_kind;

typedef struct {
    uint32_t number, time_ms;
    uint8_t kind, service, general;
    uint16_t extended, class_id;
    uint32_t ip; // Network byte order, zero for I/O events.
} eip_event;

typedef struct {
    uint32_t time_ms, run_idle;
    uint16_t status;
    uint8_t device_state, sessions, connections;
    bool run_idle_received;
    uint32_t requests, errors, opens, open_failures, closes, timeouts, last_event;
    eip_connection connection[EIP_MAX_CONNECTIONS];
} eip_status;

// Call from the OpENer thread. The other functions are safe from any thread.
void eip_status_update(void);
void eip_status_get(eip_status *copy);
bool eip_event_get(uint32_t number, eip_event *copy);
