// SPDX-License-Identifier: BSD-3-Clause

#include <hyptypes.h>
#include <compiler.h>
#include "uart.h"
#include "event_handlers.h"

void rpi5_handle_boot_cold_init(cpu_index_t cpu) {
    if (cpu == 0) {
        rpi5_console_init();
        rpi5_console_puts("Gunyah: console up\r\n");
    }
}
