// SPDX-License-Identifier: BSD-3-Clause

#include <assert.h>
#include <hyptypes.h>
#include <string.h>
#include <atomic.h>
#include <hyp_aspace.h>
#include <panic.h>
#include <partition.h>
#include <pgtable.h>
#include <spinlock.h>
#include <trace.h>

#include "event_handlers.h"
#include "uart.h"

// Defined in config
#ifndef PLATFORM_UART_BASE
#error "PLATFORM_UART_BASE not defined"
#endif
#ifndef PLATFORM_UART_SIZE
#error "PLATFORM_UART_SIZE not defined"
#endif

static rpi5_uart_t *uart;
static spinlock_t uart_lock;

static void uart_putc(const char c) {
    // Wait for TX FIFO not full (FR bit 5 is TXFF)
    // PL011 FR: TXFF is bit 5. 1 if full.
    while ((atomic_load_relaxed(&uart->fr) & (1U << 5)) != 0U) {}
    atomic_store_relaxed(&uart->dr, c);
}

void rpi5_console_puts(const char *msg) {
    spinlock_acquire(&uart_lock);
    if (uart != NULL) {
        while (*msg) {
            if (*msg == '\n') uart_putc('\r');
            uart_putc(*msg++);
        }
    }
    spinlock_release(&uart_lock);
}

void rpi5_console_init(void) {
    spinlock_init(&uart_lock);

    virt_range_result_t range = hyp_aspace_allocate(PLATFORM_UART_SIZE);
    if (range.e != OK) panic("uart: Address allocation failed.");

    pgtable_hyp_start();

    uart = (rpi5_uart_t *)range.r.base;
    error_t ret = pgtable_hyp_map(partition_get_private(), (uintptr_t)uart,
                                  PLATFORM_UART_SIZE, PLATFORM_UART_BASE,
                                  PGTABLE_HYP_MEMTYPE_NOSPEC_NOCOMBINE,
                                  PGTABLE_ACCESS_RW,
                                  VMSA_SHAREABILITY_NON_SHAREABLE);
    if (ret != OK) panic("uart: Mapping failed.");

    pgtable_hyp_commit();
    
    // PL011 initialization usually done by firmware/ATF.
    // We just need to enable UART if not enabled.
    // Check CR bit 0 (UARTEN).
    uint32_t cr = atomic_load_relaxed(&uart->cr);
    if (!(cr & 1)) {
        // Basic enable if disabled (might need baud rate setup, but assume FW did it)
        atomic_store_relaxed(&uart->cr, cr | 1 | (1<<8) | (1<<9)); // Enable, TXE, RXE
    }
}

// Hook into trace system
void
rpi5_handle_log_message(trace_id_t id, const char *str)
{
#if defined(VERBOSE) && VERBOSE
	(void)id;

	rpi5_console_puts(str);
#else
	if ((id == TRACE_ID_WARN) || (id == TRACE_ID_PANIC) ||
	    (id == TRACE_ID_ASSERT_FAILED) ||
#if defined(INTERFACE_TESTS)
	    (id == TRACE_ID_TEST) ||
#endif
	    (id == TRACE_ID_DEBUG)) {
		rpi5_console_puts(str);
	}
#endif
}
