; dumper.asm: the program the MB90549G runs from the Pico at 800000.
;
; Reads the internal mask ROM (FC0000-FFFFFF) twice and sends it out of
; UART1 (SOT1, pin 24) to the Pico. Reads only; writes nothing but RAM
; (the stack) and the UART and port 4 registers.
;
; Clock: nothing is changed after reset, so the machine clock is the
; 4 MHz crystal / 2 = 2 MHz. UART1 runs from its prescaler (divide by 2,
; 1 MHz) and the baud generator's /64 setting: 15625 baud, 8N1. The Pico
; measures the rate from the preamble in case this is wrong.
;
; Stream (all bytes as sent):
;   32 x 0x55                          preamble (for the Pico's autobaud)
;   then, for each pass (2) and each 256-byte block of FC0000-FFFFFF:
;     'B', bank, address bits 15-8, 256 data bytes, sum16 low, sum16 high
;     (sum16 = the 256 data bytes added as unsigned 16-bit)
;   'E'                                end of dump
; P40 (the STATUS LED) toggles every block and stays on when done.
;
; Build (Softune FASM907S syntax; see the README):
;   dumper/build.sh (fasm907, flnk907, f2ms, then mkheader.py)

SMR1	.EQU	0x24
SCR1	.EQU	0x25
SODR1	.EQU	0x26
SSR1	.EQU	0x27
CDCR	.EQU	0x28
PDR4	.EQU	0x04
DDR4	.EQU	0x14

; Registers (bank 0 at 0180): RW0 = read pointer, RW1 = block sum,
; R0 = byte count, R1 = bank, R2 = pass count, R3 = preamble count.
; R0-R3 share RAM with RW4/RW5, which are not used.

	.PROGRAM	dumper
	.SECTION	CODE, CODE, LOCATE=0x800000

start:  MOVW    A, #0x0900
        MOVW    SP, A               ; system stack in internal RAM (SSB = 0)
        CLRB    I:PDR4:0            ; STATUS off
        SETB    I:DDR4:0            ; P40 output

        MOV     I:CDCR, #0x8E       ; prescaler on, divide by 2
        MOV     I:SMR1, #0x21       ; async normal mode, baud generator /64, SOT1 on
        MOV     I:SCR1, #0x15       ; 8 data bits, no parity, 1 stop, clear errors, TX on

        MOV     R3, #32
pre:    MOV     A, #0x55
        CALL    putc
        DBNZ    R3, pre

        MOV     R2, #2
pass:   MOV     R1, #0xFC
bank:   MOV     A, R1
        MOV     DTB, A              ; @RW0 reads go through DTB
        MOVW    RW0, #0x0000

block:  MOV     A, I:PDR4           ; toggle STATUS
        XOR     A, #0x01
        MOV     I:PDR4, A

        MOV     A, #0x42            ; 'B'
        CALL    putc
        MOV     A, R1               ; bank
        CALL    putc
        MOVW    A, RW0              ; address bits 15-8
        SWAP
        CALL    putc

        MOVW    RW1, #0x0000
        MOV     R0, #0              ; 256 bytes
byte:   MOV     A, @RW0+
        CALL    putc
        ADDW    RW1, A              ; A = the byte, zero-extended
        DBNZ    R0, byte

        MOVW    A, RW1
        CALL    putc                ; sum low
        SWAP
        CALL    putc                ; sum high

        MOVW    A, RW0
        CMPW    A, #0x0000
        BNZ     block               ; until RW0 wraps: end of bank

        MOV     A, R1
        ADD     A, #0x01
        MOV     R1, A
        BNZ     bank                ; FC..FF, then 00 ends the pass

        DBNZ    R2, pass

        MOV     A, #0x45            ; 'E'
        CALL    putc
        SETB    I:PDR4:0            ; STATUS on: done
done:   BRA     done

; putc: send A's low byte. Keeps A.
putc:   BBC     I:SSR1:3, putc      ; wait for TDRE
        MOV     I:SODR1, A
        RET
