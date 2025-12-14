// SPDX-License-Identifier: BSD-3-Clause

#ifndef RPI5_UART_H
#define RPI5_UART_H

#include <hyptypes.h>

typedef struct {
    _Atomic uint32_t dr;      // 0x00 Data Register
    _Atomic uint32_t rsr_ecr; // 0x04 Receive Status / Error Clear
    _Atomic uint32_t reserved[4]; // 0x08-0x14
    _Atomic uint32_t fr;      // 0x18 Flag Register
    _Atomic uint32_t reserved2; // 0x1C
    _Atomic uint32_t ilpr;    // 0x20
    _Atomic uint32_t ibrd;    // 0x24 Integer Baud Rate
    _Atomic uint32_t fbrd;    // 0x28 Fractional Baud Rate
    _Atomic uint32_t lcr_h;   // 0x2C Line Control
    _Atomic uint32_t cr;      // 0x30 Control Register
    _Atomic uint32_t ifls;    // 0x34 FIFO Level Select
    _Atomic uint32_t imsc;    // 0x38 Interrupt Mask Set/Clear
    _Atomic uint32_t ris;     // 0x3C Raw Interrupt Status
    _Atomic uint32_t mis;     // 0x40 Masked Interrupt Status
    _Atomic uint32_t icr;     // 0x44 Interrupt Clear Register
} rpi5_uart_t;

void rpi5_console_init(void);
void rpi5_console_puts(const char *msg);

#endif // RPI5_UART_H
