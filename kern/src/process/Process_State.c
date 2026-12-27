// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include "ProcessManager.h"
#include <kern/kernlib.h>


errno_t Process_GetMatchingState(ProcessRef _Nonnull self, int mstate, proc_childstate_t* _Nonnull res)
{
    decl_try_err();
    bool hasMatch = false;

    mtx_lock(&self->mtx);
    if (self->run_state_reason.reason != _PROC_REASON_NONE) {
        // We only match (and care) if a reason for the most recent state change
        // has been provided.
        hasMatch = (mstate == PROC_STATE_ANY || mstate == self->run_state);
    }

    if (hasMatch) {
        res->pid = self->pid;
        res->state = self->run_state;
        res->reason = self->run_state_reason.reason;

        switch (self->run_state_reason.reason) {
            case PROC_REASON_EXITED:
                res->u.status = self->run_state_reason.u.exit_code;
                break;

            case PROC_REASON_EXCEPTION:
                res->u.excptno = self->run_state_reason.u.excptno;
                break;

            case PROC_REASON_EVENT:
                res->u.event = self->run_state_reason.u.event;
                break;

            default:
                res->u.status = 0;
                break;
        }

        // Consume the status
        self->run_state_reason.reason = _PROC_REASON_NONE;
        err = EOK;
    }
    else {
        err = EAGAIN;
    }
    mtx_unlock(&self->mtx);

    return err;
}

void _proc_set_state(ProcessRef _Nonnull _Locked self, int state, int reason, intptr_t arg)
{
    self->run_state = state;
    self->run_state_reason.reason = reason;

    switch (reason) {
        case _PROC_REASON_NONE:
        case PROC_REASON_FORCED:
            break;

        case PROC_REASON_EXITED:
            self->run_state_reason.u.exit_code = (int)arg;
            break;

        case PROC_REASON_EXCEPTION:
            self->run_state_reason.u.excptno = (int)arg;
            break;

        case PROC_REASON_EVENT:
            self->run_state_reason.u.event = (int)arg;
            break;

        default:
            abort();
    }
}

void _proc_notify_parent(ProcessRef _Nonnull self)
{
    ProcessManager_WakeupParent(gProcessManager, self);
}
