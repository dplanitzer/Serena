// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <assert.h>
#include <ext/nanotime.h>
#include <hal/sched.h>
#include <kern/sigset.h>
#include <kpi/signal.h>
#include <process/ProcessManager.h>
#include <sched/waitqueue.h>


SYSCALL_0(sig_urgent)
{
    return EOK;
}

SYSCALL_4(sig_route, int op, int signo, int target, id_t id)
{
    return Process_Sigroute(vp->proc, pa->op, pa->signo, pa->target, pa->id);
}

errno_t syscall_calc_deadline(int flags, const nanotime_t* _Nullable wtp, ticks_t* _Nonnull pOutDeadline)
{
    *pOutDeadline = TICKS_MAX;

    if ((flags & ~TIMER_ABSTIME) != 0) {
        return EINVAL;
    }

    if (wtp) {
        // Validate and use a copy of the timeout. Another vcpu could change it
        // in user space memory between our check and our use of it
        const nanotime_t wt = *wtp;

        if (!nanotime_isvalid(&wt)) {
            return EINVAL;
        }
        *pOutDeadline = wq_calc_deadline(g_mono_clock, flags, &wt);
    }

    return EOK;
}

SYSCALL_4(sig_wait, sigset_t set, int flags, const nanotime_t* _Nullable wtp, sigset_t* _Nonnull out_sigs)
{
    decl_try_err();
    const sigset_t set = pa->set;
    ticks_t deadline;
    sigset_t sigs;

    if ((set & SIGSET_STICKY) != 0) {
        return EINVAL;
    }
    if ((err = syscall_calc_deadline(pa->flags, pa->wtp, &deadline)) != EOK) {
        return err;
    }

    err = vcpu_sigwait(&vp->proc->siwa_queue, set, 0, deadline, &sigs);
    if (err == EOK) {
        *(pa->out_sigs) = sigs;
    }
    return err;
}

SYSCALL_1(sig_pending, sigset_t* _Nonnull set)
{
    sigset_t sigs;

    vcpu_pending_signals(&sigs);
    *(pa->set) = sigs & ~SIGSET_STICKY;
    return EOK;
}

SYSCALL_3(sig_send, int target, id_t id, int signo)
{
    ProcessRef pp = vp->proc;
    int target = pa->target;
    id_t target_id;

    // Sending a signal to myself?
    switch (target) {
        case SIG_TARGET_VCPU:
        case SIG_TARGET_VCPU_GROUP:
        case SIG_TARGET_VCPU_GROUP_ASAM:
            // Targeting myself
            return Process_ReceiveInternalSignal(pp, target, pa->id, pa->signo);

        case SIG_TARGET_PROC:
            if (pa->id == PROC_SELF || pa->id == pp->pid) {
                // Targeting myself
                return Process_ReceiveInternalSignal(pp, target, pa->id, pa->signo);
            }
            break;

        default:
            break;
    }


    // Sending a signal to some other process
    switch (target) {
        case SIG_TARGET_PROC:
            target_id = pa->id;     // proc_self case is handled above 
            break;

        case SIG_TARGET_PROC_CHILDREN:
            target_id = (pa->id == PROC_SELF) ? pp->pid : pa->id;
            break;

        case SIG_TARGET_PROC_GROUP:
            target_id = (pa->id == PROC_SELF) ? pp->pgrp : pa->id;
            break;

        case SIG_TARGET_PROC_PARENT:
            target_id = pp->ppid;
            target = SIG_TARGET_PROC;
            break;

        case SIG_TARGET_SESSION:
            target_id = (pa->id == PROC_SELF) ? pp->sid : pa->id;
            break;

        default:
            return EINVAL;
    }

    return Process_SendSignal(pp, target, target_id, 0, pa->signo);
}
