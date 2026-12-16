; start.asm: entry point at 800000 for dumper.c. Sets the system stack in
; internal RAM and calls main. Interrupts stay off (as after reset); the
; register bank (RP = 0) and DTB (0) are left at their reset values; DPR
; is set to 0 so direct addressing reaches the I/O registers (the
; compiler uses it for PDR4 ^= 1). dumper.c has no initialised or static
; data, so nothing is copied or cleared. build.sh places CODE_start at
; 800000 with the compiled code after it.

	.PROGRAM	start

	.SECTION	STACK, STACK, LOCATE=0x0700
	.RES.B	0x200
stack_top:

	.SECTION	CODE_start, CODE, ALIGN=1
	.GLOBAL	__start
	.IMPORT	_main

__start:
	MOV	A, #BNKSEC STACK
	MOV	SSB, A
	MOVW	A, #stack_top
	MOVW	SP, A			; S = 1 after reset: SP is SSP
	MOV	A, #0
	MOV	DPR, A			; direct page 0000xx: the I/O registers
	CALLP	_main
halt:
	BRA	halt
