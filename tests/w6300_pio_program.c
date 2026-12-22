#include <assert.h>
#include <stdio.h>
#include "w6300_pio_program.h"

int main(void)
{
    uint16_t program[3 * PHASE_INSTRUCTIONS] = {0};
    for (unsigned lanes = 1; lanes <= 4; lanes *= 2) {
        for (unsigned read = 0; read <= 1; ++read) {
            const unsigned start = read ? 2 * PHASE_INSTRUCTIONS : PHASE_INSTRUCTIONS;
            w6300_make_phase(program, start, lanes, read);
            const uint16_t *op = program + start;

            assert(op[0] == 0x80a0); // PULL BLOCK, SCLK low.
            assert(op[1] == 0x6020); // OUT X, 32, SCLK low.
            assert(op[2] == (read ? 0xa042 : (0x6000 | lanes)));
            assert(op[3] == 0xb042); // Rising edge.
            assert(op[4] == (read ? (0x5000 | lanes) : 0xb042)); // Sample after the edge.
            assert(op[5] == (0x0040 | (start + 2))); // Falling edge and X-- jump.
            assert(op[6] == 0x8020); // Completion word, SCLK low.
        }
    }
    puts("W6300 PIO instruction words and SCLK edge sequence OK");
}
