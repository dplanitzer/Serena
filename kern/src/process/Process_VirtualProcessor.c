// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include "kerneld.h"
#include <assert.h>
#include <string.h>
#include <ext/math.h>
#include <kern/_syscall.h>
#include <kern/kalloc.h>
#include <sched/vcpu_pool.h>


_Noreturn void uproc_relinquish_vcpu_self(void)
{
    _syscall(SC_vcpu_relinquish_self);
    /* NOT REACHED */
}

_Noreturn static void kproc_relinquish_vcpu_self(void)
{
    Process_RelinquishCurrentVirtualProcessor(vcpu_current()->proc);
    /* NOT REACHED */
}

errno_t _proc_alloc_user_stack(AddressSpaceRef _Nonnull as, size_t size, stk_t* _Nonnull pOutStack)
{
    decl_try_err();
    char* base = NULL;

    stk_init(pOutStack);

    // Rounding 'size' up to the page size must not overflow
    if (size > SIZE_MAX - (CPU_PAGE_SIZE - 1)) {
        return ENOMEM;
    }

    const size_t stack_size = __Ceil_PowerOf2(__max(size, PROC_DEFAULT_USER_STACK_SIZE), CPU_PAGE_SIZE);

    err = AddressSpace_Allocate(as, stack_size, (void**)&base);
    if (err == EOK) {
        pOutStack->base = base;
        pOutStack->size = stack_size;
    }

    return err;
}

errno_t _proc_acquire_vcpu(ProcessRef _Nonnull _Locked self, vcpu_func_t _Nonnull func, void* _Nullable arg, const vcpu_attr_t* _Nonnull attr, const stk_t* _Nullable ustk, intptr_t udata, vcpu_t _Nullable * _Nonnull pOutVp)
{
    decl_try_err();
    const bool is_user = _proc_is_user(self);
    vcpu_t vp = NULL;
    bool doFree = false;

    // Validate 'attr'
    if (attr->version != sizeof(vcpu_attr_t)) {
        return EINVAL;
    }
    err = validate_vcpu_policy(&attr->policy);
    if (err != EOK) {
        return err;
    }
    if (func == NULL) {
        return EINVAL;
    }


    // Don't acquire a new vcpu if we're in the process of terminating or if a
    // vcpu is replacing the process image. The exec waits for all other vcpus
    // to go away and a new vcpu would keep it waiting
    if (_proc_is_terminating(self) || (self->flags & PROC_FLAG_EXECING) == PROC_FLAG_EXECING) {
        return ECANCELED;
    }


    // Try to get a vcpu from the global pool
    vp = vcpu_pool_checkout(g_vcpu_pool);
    if (vp == NULL) {
        return ENOMEM;
    }

    
    // First wipe out the old state and create a clean slate. We do this here
    // because doing this at relinquish time would be unsafe since the vcpu is
    // still running at the start of the relinquish phase
    vcpu_reset_np(vp, &attr->policy, self->sched_nice, self->quantum_boost);


    // Setup kernel stack
    try(stk_setmaxsize(&vp->kernel_stack, min_vcpu_kernel_stack_size()));


    // Setup user stack if this is a user process. The stack is owned by the
    // address space of the process. The vcpu just points to it.
    assert(vp->user_stack.base == NULL);
    if (is_user) {
        if (ustk) {
            vp->user_stack = *ustk;
        }
        else {
            try(_proc_alloc_user_stack(&self->addr_space, attr->stack_size, &vp->user_stack));
        }
    }


    VoidFunc_0 ret_func = (is_user) ? uproc_relinquish_vcpu_self : kproc_relinquish_vcpu_self;
    vcpu_hard_reset_stacks(vp, func, arg, ret_func, is_user, true);

    
    // Setup tag, id, group id, etc
    vp->tag = (is_user) ? VP_TAG_USER : VP_TAG_SYS;
    _proc_set_vcpu_id(self, vp, self->next_avail_vcpuid++);
    vp->group_id = attr->group_id;
    vp->proc = self;
    vp->udata = udata;

    deque_add_last(&self->vcpu_queue, &vp->owner_qe);
    self->vcpu_count++;
    self->vcpu_lifetime_count++;

    clock_gettime(g_mono_clock, &vp->acquisition_time);


catch:
    if (err != EOK) {
        vcpu_pool_checkin(g_vcpu_pool, vp);
    }

    *pOutVp = vp;
    return err;
}

errno_t Process_AcquireVirtualProcessor(ProcessRef _Nonnull self, vcpu_func_t _Nonnull func, void* _Nullable arg, const vcpu_attr_t* _Nonnull pAttr, intptr_t udata, vcpu_t _Nullable * _Nonnull pOutVp, vcpuid_t* _Nullable pOutId)
{
    decl_try_err();
    vcpu_t vp = NULL;
    vcpuid_t id = 0;

    // Copy the attributes once. They may live in user space memory and another
    // vcpu of the calling process could change them while we're working
    const vcpu_attr_t attr = *pAttr;

    mtx_lock(&self->mtx);
    err = _proc_acquire_vcpu(self, func, arg, &attr, NULL, udata, &vp);
    if (err == EOK) {
        // Pick up the id while the new vcpu can't run yet. Once resumed it may
        // relinquish itself and go back to the vcpu pool at any time
        id = vp->id;
    }
    mtx_unlock(&self->mtx);

    if (err == EOK) {
        *pOutVp = vp;
        if (pOutId) {
            *pOutId = id;
        }

        if ((attr.flags & _VCPU_RESUMED) == _VCPU_RESUMED) {
            vcpu_resume(vp, false);
        }
    }

    return err;
}

void _proc_detach_vcpu(ProcessRef _Nonnull _Locked self, vcpu_t _Nonnull vp)
{
    assert(vp->proc == self);

    deque_remove(&self->vcpu_queue, &vp->owner_qe);
    _proc_set_vcpu_id(self, vp, 0);

    self->rq_usr_ticks += vp->usr_ticks;
    self->rq_sys_ticks += vp->sys_ticks;
    self->rq_wait_ticks += vp->wait_ticks;
    self->vcpu_count--;


    // The user stack belongs to the process. A vcpu in the pool has none
    stk_init(&vp->user_stack);


    // The process may be reaped and freed as soon as we drop the process lock.
    // The vcpu keeps running kernel code until it is suspended in the vcpu pool
    // and the scheduler and wait queues charge time to vp->proc in the meantime.
    // Associate the vcpu with kerneld which is never freed. vcpu_reset_np()
    // clears 'proc' when the vcpu is checked out again.
    vp->proc = gKernelProcess;
}

_Noreturn void _proc_relinquish_detached_vcpu(vcpu_t _Nonnull vp)
{
    vcpu_pool_checkin(g_vcpu_pool, vp);
    /* NOT REACHED */
}

void Process_DiscardUnstartedVirtualProcessors(ProcessRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    assert(self->pid == 0 && self->run_state == PROC_STATE_SUSPENDED);

    while (!deque_empty(&self->vcpu_queue)) {
        vcpu_t vp = vcpu_from_owner_qe(self->vcpu_queue.first);

        // The vcpu has never run since we got it from the pool and it is still
        // suspended. Its user stack is freed together with the address space
        _proc_detach_vcpu(self, vp);
        vcpu_pool_checkin(g_vcpu_pool, vp);
    }

    mtx_unlock(&self->mtx);
}

_Noreturn void Process_RelinquishCurrentVirtualProcessor(ProcessRef _Nonnull self)
{
    vcpu_t vp = vcpu_current();

    mtx_lock(&self->mtx);
    if (self->vcpu_count == 1 && !_proc_is_terminating(self) && _proc_is_user(self)) {
        // The last vcpu of a user process is relinquishing itself. This ends
        // the process. Note that this decision and the detach below are made
        // under the same lock. Otherwise two vcpus that relinquish at the same
        // time could both see that they are not the last one and leave a process
        // behind that has no vcpus.
        mtx_unlock(&self->mtx);
        Process_Terminate(self, PROC_REASON_EXITED, 0);
        /* NOT REACHED */
    }

    // We're running on the kernel stack and we'll never return to user space. So
    // nobody needs the user stack anymore. Free it while the process still
    // exists.
    if (vp->user_stack.base) {
        try_bang(AddressSpace_Free(&self->addr_space, vp->user_stack.base));
    }

    _proc_detach_vcpu(self, vp);
    mtx_unlock(&self->mtx);
    // Do not touch 'self' anymore from here on

    _proc_relinquish_detached_vcpu(vp);
    /* NOT REACHED */
}

void _proc_set_vcpu_id(ProcessRef _Nonnull _Locked self, vcpu_t _Nonnull vp, vcpuid_t id)
{
    // Process_SendSignal() looks at the table without taking our lock
    const int sps = preempt_disable();

    if (vp->id != 0) {
        vcpu_t* pp = &self->vcpu_id_table[vp->id & (PROC_VCPU_CHAIN_COUNT - 1)];

        while (*pp && *pp != vp) {
            pp = &(*pp)->id_next;
        }
        if (*pp) {
            *pp = vp->id_next;
        }
    }

    vp->id = id;
    vp->id_next = NULL;

    if (id != 0) {
        vcpu_t* pp = &self->vcpu_id_table[id & (PROC_VCPU_CHAIN_COUNT - 1)];

        vp->id_next = *pp;
        *pp = vp;
    }
    preempt_restore(sps);
}

vcpu_t _Nullable _proc_vcpu_for_id(ProcessRef _Nonnull self, vcpuid_t id)
{
    vcpu_t cvp = self->vcpu_id_table[id & (PROC_VCPU_CHAIN_COUNT - 1)];

    while (cvp && cvp->id != id) {
        cvp = cvp->id_next;
    }

    return cvp;
}

errno_t Process_GetVirtualProcessorIds(ProcessRef _Nonnull self, vcpuid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
{
    decl_try_err();
    size_t idx = 0;

    // Min is 2 because there must be one vcpu that is executing this code + the trailing 0
    if (bufSize < 2) {
        return ERANGE;
    }

    mtx_lock(&self->mtx);
    deque_for_each(&self->vcpu_queue, deque_node_t, it,
        vcpu_t cvp = vcpu_from_owner_qe(it);

        buf[idx++] = cvp->id;
        if (idx == bufSize-1) {
            break;
        }
    )

    buf[idx] = 0;
    *out_hasMore = (self->vcpu_count > idx) ? 1 : 0;

    mtx_unlock(&self->mtx);

    return err;
}
