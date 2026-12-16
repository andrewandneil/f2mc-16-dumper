# f2mc-16-dumper

A small through-hole board for reading the internal **mask ROM** of a
Fujitsu F²MC-16LX MCU, first of all the **MB90549G** (256 KB, QFP-100).
Mask-ROM parts have no flash and so no serial-programming boot ROM to
read them with.

> **Status: untested.** The board has been designed but not yet built,
> and the software is preliminary: the dumper program has only been run
> in a simulator, and the Pico firmware has never run on hardware.
> Don't rely on any of it yet.

Idea after [f2mc8dump](https://github.com/mnaberez/f2mc8dump), which
does the same for 8-bit F²MC-8L parts. The 16LX makes it simpler: its
**external vector mode** fetches the reset vector and mode data from
external memory, and the mode data can select **"internal ROM, external
bus"**, so our code runs from external memory with the internal ROM
mapped in. No mode-pin switching while powered.

Read-only by design: the dumper only reads the internal ROM and sends it
out of a UART.

Facts below are from Fujitsu's MB90540/545 Series Hardware Manual
(CM44-10108), chapters 1, 4 and 7. The manual is copyrighted and not
included here.

## How it works

1. Mode pins **MD2-MD0 = 000**: external vector mode 0, 8-bit external
   bus.
2. Out of reset the MCU reads four bytes from **external** memory at
   FFFFDC-FFFFDF: the 24-bit reset vector (DC low, DD middle, DE high)
   and the mode data byte (DF).
3. Mode data **0x40**: M1/M0 = 01, "internal ROM, external bus"; S0 = 0,
   8-bit bus. From then on FC0000-FFFFFF (and its image at 004000-00FFFF)
   is the **internal mask ROM**; RAM and I/O are internal; everything
   else is the external bus.
4. The reset vector points into external memory (800000), where the
   dumper program is. It sets the stack in internal RAM, sets up UART1,
   and sends FC0000-FFFFFF out of SOT1, with a checksum per block.
5. The "external memory" is a **Raspberry Pi Pico** (RP2040): its PIO
   watches ALE and /RD and serves the four vector bytes and the dumper
   program from its own memory. The Pico also holds the MCU in reset,
   receives SOT1 on a UART, and passes the dump to the PC over USB. It
   can log every bus cycle, so if the chip never fetches FFFFDC-FFFFDF
   (external modes disabled, wrong mode pins, no clock) we can see it.

The manual recommends internal vector mode for internal-ROM-external-bus
operation, but describes external vector mode with any bus mode in the
mode data; that combination is what this board relies on.

## External bus, 8-bit mode

| MCU pins | Function in 8-bit external bus mode |
|---|---|
| P00-P07 / AD00-AD07 (85-92) | address A0-A7, then data D0-D7 (multiplexed) |
| P10-P17 (93-100) | address A8-A15 |
| P20-P27 (1-8) | address A16-A23 (all address outputs at reset) |
| P30 / ALE (9) | address latch enable |
| P31 / /RD (10) | read strobe |
| P32 / /WR (12) | write strobe: off at reset; not used |

At reset, area 800000-FFFFFF gets **3 automatic wait cycles**. With a
4 MHz crystal and the PLL off a read lasts several microseconds, so PIO
at 125 MHz has plenty of time to latch the address and drive the data.

## Circuit

All through-hole apart from the MCU. The ICs are in DIP sockets.

**U1, MB90549G**, QFP-100 (FPT-100P-M06, 14 × 20 mm, 0.65 mm pitch),
soldered straight to the board on a hand-soldering footprint (pads
0.8 mm longer outward).

| Pin(s) | Name | Connection |
|---|---|---|
| 23, 84, 34 | VCC, AVCC | +5 V (Pico VBUS); C2 100 nF, C8 10 µF |
| 11, 42, 81 | VSS | GND |
| 35, 36, 37 | AVRH, AVRL, AVSS | GND (A/D unused) |
| 27 | C | C1 100 nF to GND (internal regulator) |
| 82, 83 | X0, X1 | Y1 4 MHz, C3/C4 22 pF |
| 80, 79 | X0A, X1A | Y2 32.768 kHz, C5/C6 22 pF |
| 77 | /RST | R4 10k to +5 V, C7 100 nF to GND, SW1 to GND, Q1 drain |
| 52 | /HST | R5 10k to +5 V |
| 49, 50, 51 | MD0-MD2 | R1-R3 10k to +5 V; J1 jumpers to GND (fit all three for mode 000) |
| 10 | /RD | R6 10k to +5 V, and to the Pico via U5 |
| 21 | SIN1 | R7 10k to +5 V (not used) |
| 85-92 | AD00-AD07 | U3 B side (Pico to MCU) and, via U2/U4 and RN1, Pico GP0-GP7 |
| 93, 94, 1, 8 | A08, A09, A16, A23 | Pico via U4 |
| 9 | ALE | Pico via U5 |
| 24 | SOT1 | Pico UART0 RX via U5 |
| 18 | P40 (STATUS) | D1 + R8 1k to GND, and Pico via U5 |
| all others | | not connected |

**MCU to Pico (5 V to 3.3 V): U2, U4, U5, 74HC4050** at 3.3 V. The
4050's inputs tolerate 5 V. AD00-AD07 go through U2/U4 and then **RN1**
(1k × 8) to GP0-GP7, so when the Pico drives the bus the 4050 outputs
are only fighting a 1k resistor. Unused 4050 inputs are tied to GND.

**Pico to MCU (3.3 V to 5 V): U3, 74HCT245** at 5 V, DIR fixed A to B
(Pico to MCU). Its TTL-level inputs take the Pico's 3.3 V, and its 5 V
outputs meet the MB90's CMOS input high level. /OE = GP8, with R10 10k
to 3.3 V so it stays off until the Pico is running. The Pico enables it
only while /RD is low in a read it is serving.

**Reset: Q1, 2N7000.** Gate = GP18 with R9 100k to GND (with the Pico
unpowered or not running, only the RC and SW1 act on reset); drain =
/RST. GP18 high holds the MCU in reset.

**A1, Raspberry Pi Pico**, on headers:

| Pico | Signal |
|---|---|
| GP0-GP7 | AD00-AD07 (via RN1 and U2/U4 in; U3 A0-A7 out) |
| GP8 | U3 /OE |
| GP9 | ALE |
| GP10 | /RD |
| GP11, GP12 | A08, A09 |
| GP13, GP14 | A16, A23 |
| GP15 | STATUS (P40) |
| GP17 | SOT1 (UART0 RX) |
| GP18 | Q1 gate |
| VBUS | +5 V for the MCU and U3 |
| 3V3 | U2, U4, U5 VCC; R10 |

**Power:** everything from the Pico's USB.

**Mounting:** three M3 holes (H1-H3).

## Memory map served by the Pico

A read with A16 = 1 and the low byte DC-DF is the vector fetch
(FFFFDC-FFFFDF); a read with A23 = 1, A16 = 0 is the program at 800000
(A08/A09 give it 1 KB). Everything else reads FF and is logged.

| CPU address | Served |
|---|---|
| FFFFDC | reset vector low byte: 00 |
| FFFFDD | middle: 00 |
| FFFFDE | high: 80 (start at 800000) |
| FFFFDF | **mode data 0x40** |
| 800000-8003FF | the dumper program |

## Software (preliminary)

### Dumper program (`dumper/`)

`dumper.c` is what the MCU runs from the Pico at 800000 (246 bytes with
`start.asm`, which sets the stack and calls `main`). It leaves the clocks as they are after reset (4 MHz crystal / 2 = 2 MHz
machine clock), sets UART1 to 15625 baud 8N1 (prescaler /2, baud
generator /64), and sends:

- 32 × 0x55, a preamble the Pico measures the baud rate from;
- for each of two passes, for each 256-byte block of FC0000-FFFFFF:
  `'B'`, bank, address bits 15-8, the 256 bytes, then their 16-bit sum
  (low byte first);
- `'E'` at the end.

STATUS (P40) toggles every block and stays on when done. It writes
nothing but the stack and the UART and port 4 registers. Two passes take
about 6 minutes.

It is built with `fcc907`, `fasm907`, `flnk907` and `f2ms` from
[f2mc-16-compiler](https://github.com/andrewandneil/f2mc-16-compiler)
(open-source replacements for Softune's C compiler, assembler, linker
and S-record converter), which also provides `mb90540.h`:

    F2MC16_COMPILER=/path/to/f2mc-16-compiler dumper/build.sh

`build.sh` places the code at 800000 and runs `mkheader.py`, which
writes `dumper.bin` and `firmware/dumper_image.h`. Both are committed,
so the Pico firmware builds without the compiler.

It has been run in
[f2mc-16-emulator](https://github.com/andrewandneil/f2mc-16-emulator)
against a random 256 KB ROM, with the program as external memory at
800000: both passes, all 2048 blocks and their sums came out right, at
the expected 15625 baud. The emulator doesn't model the external bus's
timing.

    f2emu rom.bin --ext dumper/dumper.bin@800000 --start 800000 --seconds 10 > out.bin

### Pico firmware (`firmware/`)

C, for the Raspberry Pi Pico SDK (built with SDK 2.1.1).

- **Core 1** is the external memory. A loop running from RAM watches ALE
  and /RD: it takes the address as ALE falls, and when /RD goes low on a
  read it decodes it, drives the data on GP0-GP7, enables the 74HCT245
  (GP8 low), and lets go when /RD rises. It logs the first 4096 bus
  cycles. At the reset clock a read lasts microseconds, so polling is
  fast enough; PIO can come later if needed.
- **Core 0** holds and releases reset (GP18), measures the baud rate from
  the preamble on GP17, then receives the stream on UART0, checks each
  block's sum and prints it on USB serial as text.

USB serial commands: `r` reset and dump, `l` bus log, `h` hold in reset,
`s` status.

    export PICO_SDK_PATH=/path/to/pico-sdk
    cmake -S firmware -B firmware/build
    cmake --build firmware/build
    # copy firmware/build/f2mc16_dumper.uf2 to the Pico in BOOTSEL mode

### Host script (`host/`)

`dump.py` (needs pyserial) drives the Pico:

    host/dump.py run -o rom.bin     # dump; writes rom.bin only if both passes agree
    host/dump.py log                # bus log of the last run
    host/dump.py status

If the MCU doesn't start, `dump.py log` shows what it fetched. A good
start reads FFFFDC-FFFFDF (A23 = A16 = 1, AD = dc-df) and then 800000
onwards.

## Open questions

1. Can mask parts be ordered with external vector mode disabled? (The
   hardware manual doesn't say.) If so, the chip simply won't start, and
   the Pico's bus log will show that.
2. Do the signal levels and timings all work as expected on the real
   board? Untested.

## Files

`circuits/f2mc-16-dumper/` is the KiCad project (schematic and PCB).

- `lib/f2mc16.kicad_sym`: symbols for the **MB90549G** and
  **MB90F549G** (same pinout, FPT-100P-M06 numbering), generated by
  `lib/mksym.py`.
- `lib/f2mc16.pretty/`: the hand-soldering QFP-100 footprint, and a
  2 × 3 pin header numbered to match KiCad's `Conn_02x03_Counter_Clockwise`
  symbol (J1).

## Licence

MIT; see [LICENSE](LICENSE).
