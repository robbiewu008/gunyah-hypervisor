// SPDX-License-Identifier: BSD-3-Clause

#include <assert.h>
#include <hyptypes.h>
#include <atomic.h>
#include <hyp_aspace.h>
#include <pgtable.h>
#include <panic.h>
#include <platform_irq.h>
#include <partition.h>
#include <compiler.h>
#include <cpulocal.h>
#include <trace.h>
#include <preempt.h>

#include "gicv2.h"
#include "event_handlers.h"

// These should be defined in the platform config
#ifndef PLATFORM_GICD_BASE
#error "PLATFORM_GICD_BASE not defined"
#endif
#ifndef PLATFORM_GICC_BASE
#error "PLATFORM_GICC_BASE not defined"
#endif

#define GICD_SIZE 0x1000
#define GICC_SIZE 0x2000
#define GICH_SIZE 0x2000
#define GICV_SIZE 0x2000

char *platform_gicd_base;
char *platform_gich_base; // Virtual Interface Control
void *platform_gicrs_bases = NULL;
static char *gicc_base;

#define GIC_REG(base, offset) (*(_Atomic uint32_t *)((uintptr_t)(base) + (offset)))

void gicv2_handle_boot_cold_init(cpu_index_t cpu) {
    if (cpu != 0) return;

    virt_range_result_t range;
    error_t ret;

    // Map GICD
    pgtable_hyp_start();
    range = hyp_aspace_allocate(GICD_SIZE);
    if (range.e != OK) panic("GICD alloc failed");
    platform_gicd_base = (char*)range.r.base;
    
    ret = pgtable_hyp_map(partition_get_private(), (uintptr_t)platform_gicd_base, GICD_SIZE,
                          PLATFORM_GICD_BASE, PGTABLE_HYP_MEMTYPE_NOSPEC_NOCOMBINE,
                          PGTABLE_ACCESS_RW, VMSA_SHAREABILITY_NON_SHAREABLE);
    if (ret != OK) panic("GICD map failed");
    pgtable_hyp_commit();

    // Map GICC
    pgtable_hyp_start();
    range = hyp_aspace_allocate(GICC_SIZE);
    if (range.e != OK) panic("GICC alloc failed");
    gicc_base = (char*)range.r.base;

    ret = pgtable_hyp_map(partition_get_private(), (uintptr_t)gicc_base, GICC_SIZE,
                          PLATFORM_GICC_BASE, PGTABLE_HYP_MEMTYPE_NOSPEC_NOCOMBINE,
                          PGTABLE_ACCESS_RW, VMSA_SHAREABILITY_NON_SHAREABLE);
    if (ret != OK) panic("GICC map failed");
    pgtable_hyp_commit();

    // Map GICH (Hypervisor Control)
#ifdef PLATFORM_GICH_BASE
    pgtable_hyp_start();
    range = hyp_aspace_allocate(GICH_SIZE);
    if (range.e != OK) panic("GICH alloc failed");
    platform_gich_base = (char*)range.r.base;

    ret = pgtable_hyp_map(partition_get_private(), (uintptr_t)platform_gich_base, GICH_SIZE,
                          PLATFORM_GICH_BASE, PGTABLE_HYP_MEMTYPE_NOSPEC_NOCOMBINE,
                          PGTABLE_ACCESS_RW, VMSA_SHAREABILITY_NON_SHAREABLE);
    if (ret != OK) panic("GICH map failed");
    pgtable_hyp_commit();
#endif

    // Init Distributor
    // 1. Disable Distributor
    atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_CTLR), 0);

    // 2. Disable all SPIs (Clear Enable)
    // SPIs start at 32. 32 interrupts per register.
    for (uintptr_t i = 32; i < 1020; i += 32) {
        atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_ICENABLER + (i / 32) * 4), 0xFFFFFFFF);
    }

    // 3. Clear all Pending SPIs
    for (uintptr_t i = 32; i < 1020; i += 32) {
        atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_ICPENDR + (i / 32) * 4), 0xFFFFFFFF);
    }

    // 4. Set Priority for all SPIs to lowest (0xA0 or 0x7F?? GIC usually implements top bits)
    // Using 0x7F as recommended for BCM2712.
    for (uintptr_t i = 32; i < 1020; i += 4) {
        atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_IPRIORITYR + i), 0x7F7F7F7F);
    }

    // 5. Route all SPIs to CPU0
    for (uintptr_t i = 32; i < 1020; i += 4) {
        atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_ITARGETSR + i), 0x01010101);
    }

    // 6. Configure all SPIs as Level Sensitive (00) by default
    for (uintptr_t i = 32; i < 1020; i += 16) {
        atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_ICFGR + (i / 16) * 4), 0);
    }
    
    // Enable Group 1 (NS)
    atomic_store_relaxed(&GIC_REG(platform_gicd_base, GICD_CTLR), 1);
}

void gicv2_handle_boot_cpu_cold_init(cpu_index_t cpu) {
    (void)cpu;
    // Init CPU Interface
    // Priority Mask - Unmask all
    atomic_store_relaxed(&GIC_REG(gicc_base, GICC_PMR), 0xF0);
    // Enable
    atomic_store_relaxed(&GIC_REG(gicc_base, GICC_CTLR), 1);
}

void gicv2_handle_boot_cpu_warm_init(void) {
    // Init CPU Interface for secondary CPUs
    // Priority Mask - Unmask all
    atomic_store_relaxed(&GIC_REG(gicc_base, GICC_PMR), 0xF0);
    // Enable
    atomic_store_relaxed(&GIC_REG(gicc_base, GICC_CTLR), 1);
}

irq_t platform_irq_max(void) {
    return 1019;
}

error_t platform_irq_check(irq_t irq) {
    if (irq > 1019) return ERROR_ARGUMENT_INVALID;
    return OK;
}

bool platform_irq_is_percpu(irq_t irq) {
    return irq < 32;
}

void platform_irq_enable_shared(irq_t irq) {
    uint32_t offset = GICD_ISENABLER + (irq / 32) * 4;
    uint32_t mask = 1 << (irq % 32);
    atomic_store_relaxed(&GIC_REG(platform_gicd_base, offset), mask);
}

void platform_irq_disable_shared(irq_t irq) {
    uint32_t offset = GICD_ICENABLER + (irq / 32) * 4;
    uint32_t mask = 1 << (irq % 32);
    atomic_store_relaxed(&GIC_REG(platform_gicd_base, offset), mask);
}

void platform_irq_enable_local(irq_t irq) {
     platform_irq_enable_shared(irq); // GICv2 uses same registers for SGIs/PPIs
}

void platform_irq_disable_local(irq_t irq) {
     platform_irq_disable_shared(irq);
}

void platform_irq_disable_local_nowait(irq_t irq) {
    platform_irq_disable_local(irq);
}

void platform_irq_enable_percpu(irq_t irq, cpu_index_t cpu) {
     preempt_disable();
     if (cpu == cpulocal_get_index()) {
         platform_irq_enable_local(irq);
     }
     preempt_enable();
}

void platform_irq_disable_percpu(irq_t irq, cpu_index_t cpu) {
     preempt_disable();
     if (cpu == cpulocal_get_index()) {
         platform_irq_disable_local(irq);
     }
     preempt_enable();
}

irq_result_t platform_irq_acknowledge(void) {
    uint32_t iar = atomic_load_relaxed(&GIC_REG(gicc_base, GICC_IAR));
    irq_t irq = iar & 0x3FF;
    if (irq >= 1020) return irq_result_error(ERROR_IDLE); // Spurious or None
    return irq_result_ok(irq);
}

void platform_irq_priority_drop(irq_t irq) {
    // EOImode=0 (Legacy), EOI drops priority and deactivates.
    atomic_store_relaxed(&GIC_REG(gicc_base, GICC_EOIR), irq);
}

void platform_irq_deactivate(irq_t irq) {
    (void)irq;
    // If using EOImode=1, write to DIR.
    // atomic_store_relaxed(&GIC_REG(gicc_base, GICC_DIR), irq);
}

void platform_irq_deactivate_percpu(irq_t irq, cpu_index_t cpu) {
    (void)cpu;
    platform_irq_deactivate(irq);
}

irq_trigger_result_t platform_irq_set_mode_percpu(irq_t irq, irq_trigger_t trigger, cpu_index_t cpu) {
    (void)irq; (void)trigger; (void)cpu;
    return irq_trigger_result_ok(0); 
}

// Dummy for MSI
#if defined(IRQ_HAS_MSI) && IRQ_HAS_MSI
const irq_t platform_irq_msi_base = 0;
irq_t platform_irq_msi_max(void) { return 0; }
const platform_msi_controller_t *platform_irq_msi_devices(platform_msi_controller_id_t ctrl_index) { return NULL; }
#endif

index_t platform_irq_cpu_class(cpu_index_t cpu) { 
    (void)cpu;
    return 0; 
}
