// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <assert.h>
#include <ext/nanotime.h>
#include <hal/sched.h>
#include <kern/sigset.h>
#include <process/ProcessManager.h>
#include <sched/waitqueue.h>


SYSCALL_0(sig_urgent)
{
    return EOK;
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

    if ((set & SIGSET_PRIVILEGED) != 0) {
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
    *(pa->set) = sigs & ~SIGSET_PRIVILEGED;
    return EOK;
}

SYSCALL_3(sig_send, int target, id_t id, int signo)
{
    return Process_SendSignal(vp->proc, pa->target, pa->id, pa->signo);
}
