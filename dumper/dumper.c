/* dumper.c: the program the MB90549G runs from the Pico at 800000.
 *
 * Reads the internal mask ROM (FC0000-FFFFFF) twice and sends it out of
 * UART1 (SOT1, pin 24) to the Pico. Reads only; writes nothing but RAM
 * (the stack) and the UART and port 4 registers.
 *
 * Clock: nothing is changed after reset, so the machine clock is the
 * 4 MHz crystal / 2 = 2 MHz. UART1 runs from its prescaler (divide by 2,
 * 1 MHz) and the baud generator's /64 setting: 15625 baud, 8N1. The Pico
 * measures the rate from the preamble in case this is wrong.
 *
 * Stream (all bytes as sent):
 *   32 x 0x55                          preamble (for the Pico's autobaud)
 *   then, for each pass (2) and each 256-byte block of FC0000-FFFFFF:
 *     'B', bank, address bits 15-8, 256 data bytes, sum16 low, sum16 high
 *     (sum16 = the 256 data bytes added as unsigned 16-bit)
 *   'E'                                end of dump
 * P40 (the STATUS LED) toggles every block and stays on when done.
 *
 * No initialised or static data: start.asm only sets the stack.
 */
#include "mb90540.h"

static void put(unsigned char c)
{
    while (!SSR1_TDRE)
        ;
    SODR1 = c;
}

void main(void)
{
    unsigned char pass, bank, hi, v;
    unsigned int i, sum;
    const unsigned char __far *p;

    PDR4_P40 = 0;           /* STATUS off */
    DDR4_D40 = 1;           /* P40 output */

    CDCR = 0x8E;            /* prescaler on, divide by 2 */
    SMR1 = 0x21;            /* async normal mode, baud generator /64, SOT1 on */
    SCR1 = 0x15;            /* 8 data bits, no parity, 1 stop, clear errors, TX on */

    for (i = 0; i < 32; i++)
        put(0x55);

    for (pass = 0; pass < 2; pass++) {
        bank = 0xFC;
        do {
            hi = 0;
            do {
                PDR4 ^= 0x01;   /* toggle STATUS */
                put('B');
                put(bank);
                put(hi);
                p = (const unsigned char __far *)((unsigned long)bank << 16 | (unsigned int)hi << 8);
                sum = 0;
                for (i = 0; i < 256; i++) {
                    v = p[i];
                    put(v);
                    sum += v;
                }
                put(sum);
                put(sum >> 8);
            } while (++hi != 0);
        } while (++bank != 0);
    }

    put('E');
    PDR4_P40 = 1;           /* STATUS on: done */
    for (;;)
        ;
}
