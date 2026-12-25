// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "sched.h"
#include "vcpu.h"
#include "waitqueue.h"
#include <assert.h>
#include <string.h>
#include <ext/bit.h>
#include <hal/sched.h>
#include <kern/kernlib.h>
#include <kern/sigset.h>


static void sched_dump_rdyq_locked(sched_t _Nonnull self);

static vcpu_t _Nonnull boot_vcpu_create(BootAllocator* _Nonnull bap, vcpu_func_t _Nonnull fn, void* _Nullable _Weak arg);
static vcpu_t _Nonnull idle_vcpu_create(BootAllocator* _Nonnull bap);


sched_t                 g_sched;
static struct waitqueue g_sched_wq;     // The scheduler VP waits on this queue

// Note that a quantum tick is 16.667ms
// The quantum tables are indexed by (QoS grade - VCPU_QOS_BACKGROUND)
const int8_t g_quantum_base_length[VCPU_QOS_COUNT] = {
    SCHED_QUANTUM(12),      /* Background */
    SCHED_QUANTUM(8),       /* Utility */
    SCHED_QUANTUM(4),       /* Interactive */
    SCHED_QUANTUM(2),       /* Urgent */
    SCHED_QUANTUM(1)        /* Realtime */
};
const int8_t g_quantum_max_length[VCPU_QOS_COUNT] = {
    SCHED_QUANTUM(14),      /* Background */
    SCHED_QUANTUM(10),      /* Utility */
    SCHED_QUANTUM(6),       /* Interactive */
    SCHED_QUANTUM(3),       /* Urgent */
    SCHED_QUANTUM(2)        /* Realtime */
};


void sched_create(BootAllocator* _Nonnull bap, sys_desc_t* _Nonnull sdp, vcpu_func_t _Nonnull fn, void* _Nullable _Weak ctx)
{
    sched_t self = BootAllocator_Allocate(bap, sizeof(struct sched));
    memset(self, 0, sizeof(struct sched));
    g_sched = self;


    wq_init(&g_sched_wq);
    vcpu_platform_init();


    // Initialize the boot virtual processor
    self->boot_vp = boot_vcpu_create(bap, fn, ctx);
    vcpu_resume(self->boot_vp, false);


    // Initialize the idle virtual processor
    self->idle_vp = idle_vcpu_create(bap);
    vcpu_resume(self->idle_vp, false);


    // Initialize the scheduler    
    self->running = NULL;
    sched_set_running(self, sched_highest_priority_ready(self));
    
    assert(self->scheduled == self->boot_vp);
}

// Marks 'vp' as ready and inserts it in the proper ready queue.
// Called from: _sched_switch_context()
void sched_set_ready(sched_t _Nonnull self, vcpu_t _Nonnull vp, bool doAddToTail)
{
    assert(vp != NULL);
    assert(vp->rewa_qe.prev == NULL);
    assert(vp->rewa_qe.next == NULL);
    

    vp->run_state = VCPU_STATE_READY;
    const unsigned int pri = vp->cur_priority;

    if (doAddToTail) {
        deque_add_last(&self->ready_queue.priority[pri], &vp->rewa_qe);
    }
    else {
        deque_add_first(&self->ready_queue.priority[pri], &vp->rewa_qe);
    }
    
    sched_rq_mark_populated(&self->ready_queue, pri);
}

// Takes the given virtual processor off the ready queue and marks it as running
// if requested. 'doReadyToRun' is true if the vp should be moved to running state
// in addition to moving it off the ready queue. If this is false, then the vp
// should be simply taken off the ready queue but its scheduler state should not
// be changed because it will moved back to the ready queue shortly (or enter
// suspended state shortly).
// Called from: _sched_switch_context()
void sched_set_unready(sched_t _Nonnull self, vcpu_t _Nonnull vp, bool doReadyToRun)
{
    const unsigned int pri = vp->cur_priority;
    
    if (doReadyToRun) {
        // Note that we only check the kernel stack pointer here. The user stack
        // pointer is under the control of user space and user code is free to
        // run on a stack other than the vcpu's user stack.
        if (!stk_isvalidsp(&vp->kernel_stack, vp->csw_sa)) {
            abort();
        }

        vp->run_state = VCPU_STATE_RUNNING;
    }


    deque_remove(&self->ready_queue.priority[pri], &vp->rewa_qe);
    
    if (deque_empty(&self->ready_queue.priority[pri])) {
        sched_rq_clear_populated(&self->ready_queue, pri);
    }
}

#if !defined(__M68K__)
//m68k: sched_csw.s
vcpu_t _Nullable sched_highest_priority_ready(sched_t _Nonnull self)
{
    unsigned int lzc;

#if (SCHED_POP_WORD_COUNT == 3 && SCHED_POP_WORD_WIDTH == 32)
    lzc = leading_zeros_ui(self->ready_queue.populated[2]);
    if (lzc < 32) {
        return (vcpu_t)self->ready_queue.priority[(31 - lzc) + 64].first;
    }

    lzc = leading_zeros_ui(self->ready_queue.populated[1]);
    if (lzc < 32) {
        return (vcpu_t)self->ready_queue.priority[(31 - lzc) + 32].first;
    }

    lzc = leading_zeros_ui(self->ready_queue.populated[0]);
    if (lzc < 32) {
        return (vcpu_t)self->ready_queue.priority[31 - lzc].first;
    }
    return NULL;

#elif (SCHED_POP_WORD_COUNT == 2 && SCHED_POP_WORD_WIDTH == 64)
    lzc = leading_zeros_ull(self->ready_queue.populated[1]);
    if (lzc < 64) {
        return (vcpu_t)self->ready_queue.priority[(63 - lzc) + 64].first;
    }

    // This always returns a value < 32 since the idle priority always
    // has a vcpu that's always ready to run
    lzc = leading_zeros_ull(self->ready_queue.populated[0]);
    if (lzc < 64) {
        return (vcpu_t)self->ready_queue.priority[63 - lzc].first;
    }
    return NULL;

#else
#error "unknown pop_word_t size"
#endif
}
#endif

// Context switch to the given virtual processor. 'vp' must be in ready state
// and on the ready queue. Immediately triggers a context switch to 'vp'.
// Expects that the outgoing virtual processor is either still in state running
// or that it has been transitioned to a waiting or suspended state.
// @Entry Condition: preemption disabled
void sched_switch_to(sched_t _Nonnull self, vcpu_t _Nonnull vp)
{
    sched_set_running(self, vp);
    sched_switch_context();
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Boot Virtual Processor
////////////////////////////////////////////////////////////////////////////////


_Noreturn void _vcpu_unexpected_relinquish(void)
{
    abort();
}

// Assigns one of the two priorities that are reserved for the scheduler to a newly
// initialized virtual processor. vcpu_set_policy() rejects these priorities.
static void set_reserved_priority(vcpu_t _Nonnull self, int pri)
{
    self->base_priority = (int8_t)pri;
    vcpu_on_sched_param_changed_np(self);
    vcpu_reset_quantum_np(self);
    assert(self->cur_priority == pri);
}

// Initializes a boot virtual processor. This is the virtual processor which
// is used to grandfather in the initial thread of execution at boot time. It is
// the first VP that is created for a physical processor. It then takes over
// duties for the scheduler.
// \param pVP the boot virtual processor record
// \param closure the closure that should be invoked by the virtual processor
static vcpu_t _Nonnull boot_vcpu_create(BootAllocator* _Nonnull bap, vcpu_func_t _Nonnull fn, void* _Nullable _Weak arg)
{
    decl_try_err();
    vcpu_t self = BootAllocator_Allocate(bap, sizeof(struct vcpu));
    memset(self, 0, sizeof(struct vcpu));


    // Create the VP
    vcpu_init(self);

    // Nothing else should run while we bring up the system, except if we wait for it.
    // The boot VP drops to background priority once it takes over the reaper duties
    // (see vcpu_pool_reaper_main()).
    set_reserved_priority(self, SCHED_PRI_HIGHEST);

    self->kernel_stack.size = min_vcpu_kernel_stack_size();
    self->kernel_stack.base = BootAllocator_Allocate(bap, self->kernel_stack.size);

    vcpu_hard_reset_stacks(self, (vcpu_func_t)fn, arg, _vcpu_unexpected_relinquish, false, false);
    
    return self;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Idle Virtual Processor
////////////////////////////////////////////////////////////////////////////////

static void idle_vcpu_run(void* _Nullable ctx);

// Creates an idle virtual processor. The scheduler schedules this VP if no other
// one is in state ready.
static vcpu_t _Nonnull idle_vcpu_create(BootAllocator* _Nonnull bap)
{
    decl_try_err();
    vcpu_t self = BootAllocator_Allocate(bap, sizeof(struct vcpu));
    memset(self, 0, sizeof(struct vcpu));


    // Create the VP
    vcpu_init(self);

    // No other VP can ever drop to this priority (see vcpu_on_sched_param_changed_np()).
    // This guarantees that the idle VP never takes CPU time away from a VP that has
    // work to do.
    set_reserved_priority(self, SCHED_PRI_LOWEST);

    self->kernel_stack.size = min_vcpu_kernel_stack_size();
    self->kernel_stack.base = BootAllocator_Allocate(bap, self->kernel_stack.size);

    vcpu_hard_reset_stacks(self, (vcpu_func_t)idle_vcpu_run, NULL, _vcpu_unexpected_relinquish, false, true);
    self->tag = VP_TAG_IDLE;

    return self;
}

// Puts the CPU to sleep until an interrupt occurs. The interrupt will give the
// scheduler a chance to run some other virtual processor if one is ready.
static void idle_vcpu_run(void* _Nullable ctx)
{
    while (true) {
        cpu_sleep();
    }
}
