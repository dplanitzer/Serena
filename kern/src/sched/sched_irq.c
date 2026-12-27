// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "sched.h"
#include "vcpu.h"
#include <ext/nanotime.h>
#include <hal/clock.h>
#include <hal/sched.h>
#include <kern/sigset.h>
#include <process/ProcessPriv.h>


// Invoked by the clock when a wait timeout expires
void sched_wait_timeout_irq(vcpu_t _Nonnull vp)
{
    wq_wakeup_vcpu_np(vp->waiting_on_wait_queue, vp, WAKEUP_TIMEOUT | WAKEUP_ONE, 0);
}


// Invoked at every clock tick and before sched_on_any_irq() is invoked. Runs in
// the interrupt context.
void sched_on_tick_irq(sched_t _Nonnull self, excpt_frame_t* _Nonnull efp)
{
    register vcpu_t run = (vcpu_t)self->running;

    if (run->quantum_countdown > 0) {
        run->quantum_countdown -= SCHED_QUANTUM_SCALE;
    }

    
    if (excpt_frame_isuser(efp)) {
        // User mode
        run->usr_ticks++;
        run->proc->usr_ticks++;
        self->usr_ticks++;
    }
    else {
        // System/kernel mode
        run->sys_ticks++;
        if (run->proc) {    // NULL check because boot & idle vcpus are initially not associated with the kerneld proc
            run->proc->sys_ticks++;
        }
        if (run->tag == VP_TAG_SYS) {
            self->sys_ticks++;
        }
        else {
            self->idle_ticks++;
        }
    }
}


// Invoked at the end of any and all interrupts, except if the interrupt has
// interrupted another interrupt handler (see irq_handler_done in irq_asm.s). Runs
// in the interrupt context.
void sched_on_any_irq(sched_t _Nonnull self, excpt_frame_t* _Nonnull efp)
{
    register vcpu_t run = (vcpu_t)self->running;

    // Redirect the currently running VP to sig_urgent() if it is running in user
    // mode, has an urgent signal pending and we haven't already triggered a
    // redirect previously.
    if (excpt_frame_isuser(efp) && (run->pending_sigs & SIGSET_URGENTS) != 0) {
        cpu_inject_sigurgent(efp);
    }


    if (run->quantum_countdown > 0) {
        // Quantum isn't done yet. Check for preemption
        register vcpu_t rdy = sched_highest_priority_ready(self);

        if (rdy && rdy->cur_priority > run->cur_priority) {
            sched_set_running_as_preemptor(self, rdy);
        }
    }
    else {
        // Quantum finished. Figure out who should run next or whether we should
        // run another quantum
        register vcpu_t rdy = sched_highest_priority_ready(self);

        if (rdy && rdy->cur_priority >= run->cur_priority) {
            sched_set_running(self, rdy);
        }


        // Is this a dynamic priority vcpu?
        if (!vcpu_is_fixed_pri(run)) {
            bool do_sched_params_changed = false;
            
            // Apply a penalty to the vcpu if it has never blocked. Note that it
            // keeps its quantum boost. The boost expresses how important the
            // process is to the user (e.g. it is the active application) and this
            // doesn't change just because the vcpu has used up its quantum.
            if ((run->flags & VP_FLAG_DID_WAIT) == 0) {
                run->priority_boost = 0;
                
                if (run->priority_penalty < SCHED_PRI_HIGHEST) {
                    run->priority_penalty++;
                }
                do_sched_params_changed = true;
            }


            // Decay any boost value that may exist
            if (run->priority_boost > 0) {
                run->priority_boost--;
                do_sched_params_changed = true;
            }


            if (do_sched_params_changed) {
                vcpu_on_sched_param_changed_np(run);
            }
        }

        run->flags &= ~VP_FLAG_DID_WAIT;


        // Reset the quantum
        vcpu_reset_quantum_np(run);
    }
}