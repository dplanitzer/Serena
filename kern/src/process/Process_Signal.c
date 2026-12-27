// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include <sched/sched.h>


// The vcpu can't go away or change its id while preemption is disabled. So there's no
// need to take the process lock.
static errno_t _send_signal_to_vcpu(ProcessRef _Nonnull self, vcpuid_t id, int signo)
{
    const int sps = preempt_disable();
    vcpu_t vp = (id == VCPUID_SELF) ? vcpu_current() : _proc_vcpu_for_id(self, id);

    if (vp) {
        (void)vcpu_send_signal(vp, signo);
    }
    preempt_restore(sps);

    return (vp) ? EOK : ENOVCPU;
}

static errno_t _send_signal_to_vcpu_group(ProcessRef _Nonnull self, vcpuid_t id, int signo)
{
    bool hasMatch = false;

    mtx_lock(&self->mtx);
    deque_for_each(&self->vcpu_queue, deque_node_t, it,
        vcpu_t cvp = vcpu_from_owner_qe(it);

        if (cvp->group_id == id) {
            (void)vcpu_send_signal(cvp, signo);
            hasMatch = true;
        }
    )
    mtx_unlock(&self->mtx);

    return (hasMatch) ? EOK : ENOVCPU;
}

errno_t Process_SendSignal(ProcessRef _Nonnull self, int target, vcpuid_t id, int signo)
{
    if (signo < SIG_MIN || signo > SIG_MAX) {
        return EINVAL;
    }

    switch (target) {
        case SIG_TARGET_VCPU:
            return _send_signal_to_vcpu(self, id, signo);

        case SIG_TARGET_VCPU_GROUP:
            return _send_signal_to_vcpu_group(self, id, signo);

        default:
            return EINVAL;
    }
}
