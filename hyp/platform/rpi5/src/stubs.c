// SPDX-License-Identifier: BSD-3-Clause

#include <hyptypes.h>
#include <compiler.h>
#include <assert.h>
#include <platform_cpu.h>
#include <platform_ipi.h>
#include <virq.h>
#include <ipi.h>
#include <psci.h>
#include <log.h>
#include <panic.h>
#include <platform_mem.h>
#include <vic.h>
#include <platform_psci.h>
#include <smccc.h>
#include <smccc_platform.h>
#include <platform_security.h>
#include <platform_pmu.h>
#include <platform_features.h>
#include <platform_prng.h>
#include <partition.h>
#include <trace.h>

// Added for implementation
#include "../../psci_smc/include/psci_smc.h"
#include "../../gicv2/include/gicv2.h"
#include <atomic.h>
#include <cpulocal.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreserved-identifier"
extern char rpi5_entry_cold_secondary[];
#pragma clang diagnostic pop

// Prototypes for weak stubs
void vcpu_context_switch_cpu_save(void);
void vcpu_context_switch_cpu_load(void);

static platform_ram_info_t rpi5_ram_info;

bool platform_cpu_exists(cpu_index_t cpu) { 
    return cpu < PLATFORM_MAX_CORES;
}

error_t platform_cpu_on(cpu_index_t cpu) { 
    // RPi5 MPIDR assumption: Aff0 is cpu index (0-3)
    // Use psci_mpidr_cast to convert integer to bitfield struct
    return psci_smc_cpu_on(psci_mpidr_cast((uint64_t)cpu), (register_t)rpi5_entry_cold_secondary, 0);
}

_Noreturn void platform_cpu_off(void) { 
    (void)psci_smc_cpu_off();
    while(true);
}

_Noreturn void platform_system_reset(void) { 
    (void)psci_smc_system_reset();
    while(true);
}

void platform_ipi_others(void) {
    // Send SGI 0 to all other CPUs (TargetListFilter = 1)
    uint32_t val = (1U << 24) | 0;
    atomic_store_relaxed((_Atomic uint32_t *)(void *)(platform_gicd_base + GICD_SGIR), val);
}

void platform_ipi_one(cpu_index_t cpu) {
    // Send SGI 0 to specific CPU (TargetListFilter = 0, CPUTargetList = 1 << cpu)
    if (cpu >= 8) return; // GICv2 SGIR only supports 8 CPUs in target list directly usually
    uint32_t val = ((uint32_t)(1U << cpu) << 16) | 0;
    atomic_store_relaxed((_Atomic uint32_t *)(void *)(platform_gicd_base + GICD_SGIR), val);
}

error_t platform_ram_probe(void) {
	rpi5_ram_info.num_ranges = 1U;
	rpi5_ram_info.ram_range[0].base = PLATFORM_DDR_BASE;
	rpi5_ram_info.ram_range[0].size = PLATFORM_DDR_SIZE;
	return OK;
}

platform_ram_info_t *platform_get_ram_info(void) {
	if (rpi5_ram_info.num_ranges == 0U) {
		(void)platform_ram_probe();
	}
	return &rpi5_ram_info;
}

void platform_add_root_heap(partition_t *partition) {
	size_t trace_size      = TRACE_AREA_SIZE;
	size_t heap_extra_size = EXTRA_ROOT_HEAP_SIZE;
	size_t priv_size       = EXTRA_PRIVATE_HEAP_SIZE;

	uint64_t alloc_size = trace_size + heap_extra_size + priv_size;

	paddr_t base = PLATFORM_DDR_BASE + PLATFORM_DDR_SIZE - alloc_size;

	error_t err = partition_mem_donate(partition, base, priv_size,
					   partition_get_private(), false);
	if (err != OK) {
		panic("Error donating memory");
	}

	err = partition_map_and_add_heap(partition_get_private(), base,
					 priv_size);
	if (err != OK) {
		panic("Error adding private heap memory");
	}

	base += priv_size;
	alloc_size -= priv_size;

	err = partition_map_and_add_heap(partition, base, alloc_size);
	if (err != OK) {
		panic("Error adding root partition heap memory");
	}

	trace_init(partition, trace_size);
}

// VIC Stubs - Returning OK to allow VM creation
error_t vic_bind_shared(virq_source_t *source, vic_t *vic, virq_t virq, virq_trigger_t trigger) {
    (void)source; (void)vic; (void)virq; (void)trigger;
    return OK;
}

void vic_unbind(virq_source_t *source) {
    (void)source;
}

void vic_unbind_sync(virq_source_t *source) {
    (void)source;
}

error_t vic_bind_private_vcpu(virq_source_t *source, thread_t *vcpu, virq_t virq, virq_trigger_t trigger) {
    (void)source; (void)vcpu; (void)virq; (void)trigger;
    return OK;
}

vic_t *vic_get_vic(const thread_t *thread) {
    (void)thread;
    return NULL;
}

error_t platform_psci_set_suspend_mode(psci_mode_t mode) {
    (void)mode;
    return OK;
}

psci_cpu_state_t platform_psci_deepest_cpu_state(cpu_index_t cpu) {
    (void)cpu;
    return (psci_cpu_state_t)0;
}

psci_cpu_state_t platform_psci_get_cpu_state(psci_suspend_powerstate_t suspend_state) {
    (void)suspend_state;
    return (psci_cpu_state_t)0;
}

psci_cpu_state_t platform_psci_shallowest_cpu_state(psci_cpu_state_t state1, psci_cpu_state_t state2) {
    (void)state1; (void)state2;
    return (psci_cpu_state_t)0;
}

void platform_psci_set_cpu_state(psci_suspend_powerstate_t *suspend_state, psci_cpu_state_t cpu_state) {
    (void)suspend_state; (void)cpu_state;
}

bool platform_psci_is_cpu_poweroff(psci_cpu_state_t cpu_state) {
    (void)cpu_state;
    return false;
}

bool_result_t platform_cpu_suspend(platform_power_state_t power_state) {
    (void)power_state;
    return bool_result_error(ERROR_UNIMPLEMENTED);
}

psci_ret_t platform_psci_suspend_state_validation(psci_suspend_powerstate_t suspend_state, cpu_index_t cpu, psci_mode_t mode) {
    (void)suspend_state; (void)cpu; (void)mode;
    return PSCI_RET_SUCCESS;
}

psci_suspend_powerstate_stateid_t platform_psci_deepest_cpu_level_stateid(cpu_index_t cpu) {
    (void)cpu;
    psci_suspend_powerstate_stateid_t ret = {0};
    return ret;
}

psci_suspend_powerstate_stateid_t platform_psci_deepest_cluster_level_stateid(cpu_index_t cpu) {
    (void)cpu;
    psci_suspend_powerstate_stateid_t ret = {0};
    return ret;
}

bool smccc_handle_smc_platform_call(register_t *args, bool is_hvc) {
    (void)args; (void)is_hvc;
    return false;
}

bool platform_security_state_debug_disabled(void) {
    return false;
}

void platform_pmu_hw_irq_deactivate(void) {
}

bool_result_t virq_assert(virq_source_t *source, bool edge_only) {
    (void)source; (void)edge_only;
    // Stub: pretend success
    return bool_result_ok(true);
}

error_t virq_clear(virq_source_t *source) {
    (void)source;
    return OK;
}

bool_result_t virq_query(virq_source_t *source) {
    (void)source;
    // Stub: pretend not pending
    return bool_result_ok(false);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wunused-function"

__attribute__((weak)) long hypercall_hwirq_bind_virq(void) { return -1; }
__attribute__((weak)) long hypercall_hwirq_unbind_virq(void) { return -1; }
__attribute__((weak)) long hypercall_vic_configure(void) { return -1; }
__attribute__((weak)) long hypercall_vic_attach_vcpu(void) { return -1; }
__attribute__((weak)) long hypercall_vic_bind_msi_source(void) { return -1; }
__attribute__((weak)) long hypercall_prng_get_entropy(void) { return -1; }

#pragma clang diagnostic pop

error_t platform_get_serial(uint32_t data[4]) {
    (void)data;
    return ERROR_UNIMPLEMENTED;
}

error_t platform_get_entropy(platform_prng_data256_t *data) {
    (void)data;
    return ERROR_UNIMPLEMENTED;
}

error_t platform_psci_get_index_by_level(cpu_index_t cpu, uint32_t *start_idx, uint32_t *count, uint32_t level) {
    (void)cpu; (void)start_idx; (void)count; (void)level;
    return ERROR_UNIMPLEMENTED;
}

bool platform_psci_is_cluster_active(psci_cluster_state_L3_t cluster_state) {
    (void)cluster_state;
    return true;
}

bool platform_psci_is_cpu_active(psci_cpu_state_t cpu_state) {
    (void)cpu_state;
    return true;
}

bool platform_pgtable_undergoing_bbm(void) {
    return false;
}

platform_cpu_features_t platform_get_cpu_features(void) {
    platform_cpu_features_t f = {0};
    return f;
}

__attribute__((weak)) void vcpu_context_switch_cpu_save(void) {}
__attribute__((weak)) void vcpu_context_switch_cpu_load(void) {}

uint32_t platform_cpu_stack_size(void) {
    return BOOT_STACK_SIZE;
}

extern int strncmp(const char *s1, const char *s2, size_t n);

int strncmp(const char *s1, const char *s2, size_t n) {
    while (n && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
        n--;
    }
    if (n == 0) {
        return 0;
    }
    return *(const unsigned char *)s1 - *(const unsigned char *)s2;
}
