// SPDX-License-Identifier: BSD-3-Clause

#include <hypconstants.h>

#include <asm/asm_defs.inc>

	.section .text.boot

// ARM64 Linux kernel image header (required by RPi5 bootloader)
// See: https://www.kernel.org/doc/Documentation/arm64/booting.txt
__arm64_header:
	b	__entry_el2		// branch to kernel start (offset 0x0)
	.long	0			// reserved (offset 0x4)
	.quad	0x380000		// text_offset: load at 0x400000 (0x80000 + 0x380000) (offset 0x8)
	.quad	_image_size		// image_size (offset 0x10)
	.quad	0			// flags (offset 0x18)
	.quad	0			// reserved (offset 0x20)
	.quad	0			// reserved (offset 0x28)
	.quad	0			// reserved (offset 0x30)
	.long	0x644d5241		// magic: "ARM\x64" (offset 0x38)
	.long	0			// reserved (offset 0x3c)

function __entry_el2, section=nosection
#if defined(RPI5_EARLY_UART_PRINT) && (RPI5_EARLY_UART_PRINT != 0)
	abs64	x9, PLATFORM_UART_BASE
#endif

	// Ensure we actually started in EL2 before touching EL2 system regs.
	mrs	x12, CurrentEL
	and	x12, x12, #0xc

#if defined(RPI5_EARLY_UART_PRINT) && (RPI5_EARLY_UART_PRINT != 0)
	// Best-effort: if firmware entered with MMU enabled, UART access at a
	// physical address may fault unless the mapping is identity. Disable MMU
	// at the current EL before any MMIO.
	cmp	x12, #0xc
	b.eq	9f			// EL3
	cmp	x12, #0x8
	b.eq	8f			// EL2
	cmp	x12, #0x4
	b.eq	7f			// EL1
	b	6f

9:	mrs	x10, SCTLR_EL3
	bic	x10, x10, #1		// M
	msr	SCTLR_EL3, x10
	isb
	b	6f

8:	mrs	x10, SCTLR_EL2
	bic	x10, x10, #1		// M
	msr	SCTLR_EL2, x10
	isb
	b	6f

7:	mrs	x10, SCTLR_EL1
	bic	x10, x10, #1		// M
	msr	SCTLR_EL1, x10
	isb

6:
#endif

	// If we're in EL3, configure and drop to EL2
	cmp	x12, #0xc
	b.ne	1f			// Not EL3, continue

	// EL3 -> EL2 transition
	// Configure SCR_EL3: NS=1, HCE=1, RW=1
	mrs	x10, SCR_EL3
	orr	x10, x10, #(1 << 0)	// SCR_EL3.NS
	orr	x10, x10, #(1 << 8)	// SCR_EL3.HCE
	orr	x10, x10, #(1 << 10)	// SCR_EL3.RW
	msr	SCR_EL3, x10
	isb

	// Disable EL2 MMU before transition
	mrs	x10, SCTLR_EL2
	bic	x10, x10, #1		// M
	bic	x10, x10, #4		// C
	bic	x10, x10, #0x1000	// I
	msr	SCTLR_EL2, x10
	isb

	// Set SPSR_EL3 for EL2h mode (0x3c9)
	mov	x10, #0x3c9
	msr	SPSR_EL3, x10

	// Set ELR_EL3 to continue at label 0f (EL2 entry)
	adr	x10, 0f
	msr	ELR_EL3, x10

	// ERET to EL2
	eret

1:
	cmp	x12, #0x8
	b.eq	0f

#if defined(RPI5_EARLY_UART_PRINT) && (RPI5_EARLY_UART_PRINT != 0)
	// Print "EL<digit>\r\n" and spin forever.
	// Wait TXFF
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	mov	w11, 'E'
	str	w11, [x9, #0x00]

1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	mov	w11, 'L'
	str	w11, [x9, #0x00]

	lsr	x13, x12, #2
	add	w11, w13, '0'
1:	ldr	w14, [x9, #0x18]
	tst	w14, #0x20
	b.ne	1b
	str	w11, [x9, #0x00]

1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	mov	w11, '\r'
	str	w11, [x9, #0x00]

1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	mov	w11, '\n'
	str	w11, [x9, #0x00]
#endif

2:	wfi
	b	2b

0:
#if defined(RPI5_EARLY_UART_PRINT) && (RPI5_EARLY_UART_PRINT != 0)
	// --- EARLY PRINT DEBUG (PL011) ---
	// Note: leave this disabled by default; MMIO faults here happen before
	// EL2 exception vectors are installed.

	// Wait TXFF
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	// Print 'G'
	mov	w11, 'G'
	str	w11, [x9, #0x00]

	// Wait TXFF
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	// Print 'u'
	mov	w11, 'u'
	str	w11, [x9, #0x00]

	// Wait TXFF
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	// Print 'n'
	mov	w11, 'n'
	str	w11, [x9, #0x00]

	// Wait TXFF
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	// Print '\r'
	mov	w11, '\r'
	str	w11, [x9, #0x00]

	// Wait TXFF
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	// Print '\n'
	mov	w11, '\n'
	str	w11, [x9, #0x00]
	// -------------------------
#endif

	// Enable I-cache (preserve implementation-defined/RES1 bits).
	mrs	x10, SCTLR_EL2
	orr	x10, x10, #(1 << 12)	// SCTLR_EL2.I
	msr	SCTLR_EL2, x10
	isb

#if defined(RPI5_EARLY_UART_PRINT) && (RPI5_EARLY_UART_PRINT != 0)
	// If we got here, the SCTLR_EL2 write didn't trap/hang.
1:	ldr	w11, [x9, #0x18]
	tst	w11, #0x20
	b.ne	1b
	mov	w11, 'I'
	str	w11, [x9, #0x00]
#endif

	// Dummy seed
	mov x0, 0
	mov x1, 0
	mov x2, 0
	mov x3, 0

	mrs	x4, MPIDR_EL1
	ubfx	x4, x4, MPIDR_EL1_AFF0_SHIFT, MPIDR_EL1_AFF0_BITS

	b	aarch64_init
function_end __entry_el2

function rpi5_entry_cold_secondary
	mrs	x1, MPIDR_EL1
	ubfx	x1, x1, MPIDR_EL1_AFF0_SHIFT, MPIDR_EL1_AFF0_BITS
	b	aarch64_secondary_init
function_end rpi5_entry_cold_secondary

function rpi5_entry_warm
	b	aarch64_warm_init
function_end rpi5_entry_warm
