// © 2021 Qualcomm Innovation Center, Inc. All rights reserved.
//
// SPDX-License-Identifier: BSD-3-Clause

#include <assert.h>
#include <hyptypes.h>

#include <cspace.h>
#include <qcbor.h>
#include <memextent.h>
#include <object.h>
#include <panic.h>
#include <partition.h>
#include <partition_alloc.h>
#include <spinlock.h>

#include "event_handlers.h"

static memextent_t *
create_memextent(partition_t *root_partition, cspace_t *root_cspace,
		 paddr_t phys_base, size_t size, pgtable_access_t access,
		 memextent_memtype_t memtype, cap_id_t *new_cap_id)
{
	bool device_mem = (memtype == MEMEXTENT_MEMTYPE_DEVICE);

	memextent_create_t     params_me = { .memextent = NULL,
					     .memextent_device_mem = device_mem };
	memextent_ptr_result_t me_ret;
	me_ret = partition_allocate_memextent(root_partition, params_me);
	if (me_ret.e != OK) {
		panic("Failed creation of memextent");
	}
	memextent_t *me = me_ret.r;

	memextent_attrs_t attrs = memextent_attrs_default();
	memextent_attrs_set_access(&attrs, access);
	memextent_attrs_set_memtype(&attrs, memtype);
#if defined(MODULE_MEM_MEMEXTENT_SPARSE)
	if (device_mem) {
		memextent_attrs_set_type(&attrs, MEMEXTENT_TYPE_SPARSE);
	}
#endif

	spinlock_acquire(&me->header.lock);
	error_t ret = memextent_configure(me, phys_base, size, attrs);
	if (ret != OK) {
		panic("Failed configuration of memextent");
	}
	spinlock_release(&me->header.lock);

	object_ptr_t obj_ptr;
	obj_ptr.memextent	  = me;
	cap_id_result_t capid_ret = cspace_create_master_cap(
		root_cspace, obj_ptr, OBJECT_TYPE_MEMEXTENT);
	if (capid_ret.e != OK) {
		panic("Error create memextent cap id.");
	}

	ret = object_activate_memextent(me);
	if (ret != OK) {
		panic("Failed activation of mem extent");
	}

	*new_cap_id = capid_ret.r;

	return me;
}

void
rpi5_handle_rootvm_init(partition_t *root_partition, cspace_t *root_cspace,
			hyp_env_data_t *hyp_env,
			qcbor_enc_ctxt_t *qcbor_enc_ctxt)
{
	assert(qcbor_enc_ctxt != NULL);
	assert(root_partition != NULL);
	assert(root_cspace != NULL);
	assert(hyp_env != NULL);
	(void)hyp_env;

	paddr_t hlos_vm_base = HLOS_VM_DDR_BASE;
	paddr_t hlos_vm_size = HLOS_VM_DDR_SIZE;

	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "hlos_vm_base",
				   hlos_vm_base);
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "hlos_vm_size",
				   hlos_vm_size);
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "entry_hlos",
				   HLOS_ENTRY_POINT);
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "hlos_dt_base",
				   HLOS_DT_BASE);
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "hlos_ramfs_base",
				   HLOS_RAM_FS_BASE);

	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "device_me_base",
				   PLATFORM_DEVICES_BASE);
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "device_me_size",
				   PLATFORM_DEVICES_SIZE);

#if defined(WATCHDOG_DISABLE)
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "watchdog_supported", false);
#endif

	cap_id_t device_me_capid;
	memextent_t *me = create_memextent(
		root_partition, root_cspace, PLATFORM_DEVICES_BASE,
		PLATFORM_DEVICES_SIZE, PGTABLE_ACCESS_RW,
		MEMEXTENT_MEMTYPE_DEVICE, &device_me_capid);

	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "device_me_capid",
				   device_me_capid);

	memextent_ptr_result_t me_ret;

	// memextent_derive() takes an offset from the parent memextent base.
	paddr_t gicd_offset = PLATFORM_GICD_BASE - PLATFORM_DEVICES_BASE;
	me_ret = memextent_derive(me, gicd_offset, 0x10000U,
				  MEMEXTENT_MEMTYPE_DEVICE, PGTABLE_ACCESS_RW,
				  MEMEXTENT_TYPE_BASIC);
	if (me_ret.e != OK) {
		panic("Failed creation of gicd memextent");
	}

	paddr_t uart_offset = PLATFORM_UART_BASE - PLATFORM_DEVICES_BASE;
	me_ret = memextent_derive(me, uart_offset, PLATFORM_UART_SIZE,
				  MEMEXTENT_MEMTYPE_DEVICE, PGTABLE_ACCESS_RW,
				  MEMEXTENT_TYPE_BASIC);
	if (me_ret.e != OK) {
		panic("Failed creation of uart memextent");
	}

	object_ptr_t obj_ptr;
	obj_ptr.memextent	  = me_ret.r;
	cap_id_result_t capid_ret = cspace_create_master_cap(
		root_cspace, obj_ptr, OBJECT_TYPE_MEMEXTENT);
	if (capid_ret.e != OK) {
		panic("Error create memextent cap id.");
	}

	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "uart_address",
				   PLATFORM_UART_BASE);
	QCBOREncode_AddUInt64ToMap(qcbor_enc_ctxt, "uart_me_capid",
				   capid_ret.r);
}
