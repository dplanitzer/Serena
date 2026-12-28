// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "__vcpu.h"
#include <assert.h>
#include <serena/spinlock.h>
#include <serena/_syscall.h>


spinlock_t  __g_lock;
deque_t        __g_all_vcpus;
struct vcpu __g_main_vcpu;
deque_t        __g_vcpu_keys;

// For libdispatch
static struct vcpu_key  __g_dispatch_key;
vcpu_key_t              __os_dispatch_key;


// _syscall() in syscall.s uses the offset directly
__STATIC_ASSERT(offsetof(struct vcpu, uerrno) == 8, vcpu_uerrno_offset);


void __vcpu_init(void)
{
    vcpu_ids_info_t ids_info;

    __g_lock = SPINLOCK_INIT;
    __g_all_vcpus = DEQUE_INIT;
    __g_vcpu_keys = DEQUE_INIT;


    const int r = _syscall3(SC_vcpu_info, VCPUID_SELF, VCPU_INFO_IDS, &ids_info);
    if (r != 0) {
        _syscall1(SC_proc_exit, 1);
        /* NOT REACHED */
    }

    // Init the user space data for the main vcpu
    __g_main_vcpu.qe = DEQUE_NODE_INIT;
    __g_main_vcpu.uerrno = 0;
    __g_main_vcpu.id = ids_info.id;
    __g_main_vcpu.group_id = ids_info.group_id;
    __g_main_vcpu.func = NULL;
    __g_main_vcpu.arg = 0;
    __g_main_vcpu.specific_tab = NULL;
    __g_main_vcpu.specific_capacity = 0;
    (void)_syscall1(SC_vcpu_setdata, (intptr_t)&__g_main_vcpu);
    deque_add_last(&__g_all_vcpus, &__g_main_vcpu.qe);


    // Init the vcpu_key_t for libdispatch. We do it here so that libdispatch
    // can access the key without having to go through a lock (which would be
    // necessary if it would have to allocate it dynamically itself).
    __g_dispatch_key.qe = DEQUE_NODE_INIT;
    __g_dispatch_key.destructor = NULL;
    __os_dispatch_key = &__g_dispatch_key;
    deque_add_last(&__g_vcpu_keys, &__g_dispatch_key.qe);
}
