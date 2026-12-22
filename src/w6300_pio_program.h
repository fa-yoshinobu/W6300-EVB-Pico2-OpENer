#pragma once

#include <stdint.h>
#include <string.h>
#include <hardware/pio_instructions.h>

static inline uint16_t with_clock(uint16_t insn, unsigned high)
{
    return insn | pio_encode_sideset(1, high);
}

/* Four state-machine cycles per SCLK period. Start and stop with SCLK low.
 * TX reports completion only after the final falling edge. RX auto-pushes
 * each byte and then reports completion with a separate FIFO word.
 */
enum { PHASE_INSTRUCTIONS = 7 };

static inline void w6300_make_phase(uint16_t *program, unsigned start, unsigned width, bool receive)
{
    const uint16_t instructions[] = {
        with_clock(pio_encode_pull(false, true), 0),
        with_clock(pio_encode_out(pio_x, 32), 0),
        with_clock(receive ? pio_encode_nop() : pio_encode_out(pio_pins, width), 0),
        with_clock(pio_encode_nop(), 1),
        with_clock(receive ? pio_encode_in(pio_pins, width) : pio_encode_nop(), 1),
        with_clock(pio_encode_jmp_x_dec(start + 2), 0),
        with_clock(pio_encode_push(false, true), 0),
    };
    memcpy(program + start, instructions, sizeof instructions);
}
