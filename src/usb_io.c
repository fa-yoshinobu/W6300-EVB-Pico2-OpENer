/* Line protocol for the PC GUI on the second USB CDC ACM port.
 * I                 -> I W6300-VIO 1
 * G                 -> S <inputs> <outputs> <forced mask> <network state>
 * F <offset> <hex>  force input bytes, replies like G
 * R [offset length] return input bytes to automatic, replies like G
 * N                 -> N <time ms> <identity status> <state> <run/idle or -> <sessions> <connections>
 *                      <requests> <errors> <opens> <open failures> <closes> <timeouts> <last event>
 * C <index>         -> C <type> <state> <class> <multicast> <ip> <vendor> <originator serial> <serial>
 *                      <O>T instance> <T>O instance> <O>T id> <T>O id> <O>T us> <T>O us>
 *                      <multiplier> <watchdog ms> <received sequence> <sent sequence>, from the last N
 * L <number>        -> L <number> <time ms> <kind> <service> <class> <general> <extended> <ip>
 * Anything else     -> E
 */
#include <stdlib.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include "eip_status.h"
#include "virtual_io.h"

static const struct device *const port = DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart1));

static eip_status eip; // Used only by this thread.

static void reply(const char *text) {
    for (; *text; ++text) uart_poll_out(port, *text);
    uart_poll_out(port, '\n');
}

static void reply_state(void) {
    virtual_io_state state;
    char inputs[2 * INPUT_SIZE + 1], outputs[2 * OUTPUT_SIZE + 1], line[80];
    virtual_io_snapshot(&state);
    bin2hex(state.inputs, sizeof state.inputs, inputs, sizeof inputs);
    bin2hex(state.outputs, sizeof state.outputs, outputs, sizeof outputs);
    snprintk(line, sizeof line, "S %s %s %04x %d", inputs, outputs, state.forced, state.network);
    reply(line);
}

static bool parse_number(char **cursor, size_t *value) {
    char *end;
    if (**cursor < '0' || **cursor > '9') return false;
    *value = strtoul(*cursor, &end, 10);
    if (*end == ' ') ++end;
    *cursor = end;
    return true;
}

static bool force(char *args) {
    uint8_t data[INPUT_SIZE];
    size_t offset, digits;
    if (!parse_number(&args, &offset)) return false;
    digits = strlen(args);
    if (digits == 0 || digits % 2 || digits > 2 * sizeof data) return false;
    return hex2bin(args, digits, data, sizeof data) == digits / 2 &&
           virtual_io_force(offset, data, digits / 2);
}

static bool release(char *args) {
    size_t offset, len;
    if (!*args) return virtual_io_release(0, INPUT_SIZE);
    return parse_number(&args, &offset) && parse_number(&args, &len) && !*args &&
           virtual_io_release(offset, len);
}

static void reply_status(void) {
    char line[200], run_idle[9] = "-";
    eip_status_get(&eip);
    if (eip.run_idle_received) snprintk(run_idle, sizeof run_idle, "%x", eip.run_idle);
    snprintk(line, sizeof line, "N %u %04x %u %s %u %u %u %u %u %u %u %u %u", eip.time_ms, eip.status,
             eip.device_state, run_idle, eip.sessions, eip.connections, eip.requests, eip.errors,
             eip.opens, eip.open_failures, eip.closes, eip.timeouts, eip.last_event);
    reply(line);
}

static bool reply_connection(char *args) {
    char line[200];
    size_t index;
    if (!parse_number(&args, &index) || *args || index >= eip.connections) return false;
    const eip_connection *c = &eip.connection[index];
    const uint8_t *ip = (const uint8_t *)&c->ip;
    snprintk(line, sizeof line, "C %u %u %u %u %u.%u.%u.%u %u %08x %04x %u %u %08x %08x %u %u %u %u %u %u",
             c->type, c->state, c->transport_class, c->multicast, ip[0], ip[1], ip[2], ip[3], c->vendor,
             c->originator_serial, c->serial, c->consumed_instance, c->produced_instance, c->o_to_t_id,
             c->t_to_o_id, c->o_to_t_rpi, c->t_to_o_rpi, c->multiplier, c->watchdog_ms,
             c->received_sequence, c->sent_sequence);
    reply(line);
    return true;
}

static bool reply_event(char *args) {
    char line[100];
    size_t number;
    eip_event e;
    if (!parse_number(&args, &number) || *args || !eip_event_get(number, &e)) return false;
    const uint8_t *ip = (const uint8_t *)&e.ip;
    snprintk(line, sizeof line, "L %u %u %u %02x %u %02x %04x %u.%u.%u.%u", e.number, e.time_ms, e.kind,
             e.service, e.class_id, e.general, e.extended, ip[0], ip[1], ip[2], ip[3]);
    reply(line);
    return true;
}

static void execute(char *line) {
    char *args = line[1] == ' ' ? line + 2 : line + 1;
    if (!strcmp(line, "I")) reply("I W6300-VIO 1");
    else if (!strcmp(line, "G") || (line[0] == 'F' && line[1] == ' ' && force(args)) ||
             (line[0] == 'R' && (!line[1] || line[1] == ' ') && release(args))) reply_state();
    else if (!strcmp(line, "N")) reply_status();
    else if (line[0] == 'C' && line[1] == ' ' && reply_connection(args)) return;
    else if (line[0] == 'L' && line[1] == ' ' && reply_event(args)) return;
    else reply("E");
}

static void usb_io_thread(void *a, void *b, void *c) {
    char line[64];
    size_t used = 0;
    bool overflow = false;
    if (!device_is_ready(port)) return;
    for (;;) {
        unsigned char ch;
        if (uart_poll_in(port, &ch) < 0) {
            k_msleep(5);
            continue;
        }
        if (ch == '\r') continue;
        if (ch != '\n') {
            if (used < sizeof line - 1) line[used++] = ch;
            else overflow = true;
            continue;
        }
        line[used] = 0;
        if (overflow) reply("E");
        else if (used) execute(line);
        used = 0;
        overflow = false;
    }
}
// Lower priority than the OpENer loop in main.
K_THREAD_DEFINE(usb_io, 2048, usb_io_thread, NULL, NULL, NULL, 7, 0, 0);
