// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <evm/EventMonitor.h>
#include <handler/EventMonitorHandler.h>
#include <kern/sigset.h>
#include <kpi/evm.h>
#include <process/ProcessManager.h>


// Returns the handler of the event monitor 'd'. The caller must release it.
static errno_t _copy_monitor(ProcessRef _Nonnull pp, int d, HandlerRef _Nullable * _Nonnull pOutHnd)
{
    decl_try_err();
    HandlerRef hnd = NULL;

    err = HandlerTable_CopyHandler(&pp->HandlerTable, d, &hnd, NULL);
    if (err == EOK && !instanceof(hnd, EventMonitorHandler)) {
        Object_Release(hnd);
        hnd = NULL;
        err = EINVAL;
    }

    *pOutHnd = hnd;
    return err;
}


SYSCALL_2(evm_create, size_t post_capacity, int* _Nonnull pOutFd)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd = NULL;
    int fd = -1;

    err = EventMonitorHandler_Create(pa->post_capacity, &hnd);
    if (err == EOK) {
        err = HandlerTable_AdoptHandler(&pp->HandlerTable, hnd, 0, &fd);
        if (err != EOK) {
            Object_Release(hnd);
        }
    }

    *(pa->pOutFd) = fd;
    return err;
}

static errno_t _apply_change(ProcessRef _Nonnull pp, EventMonitorRef _Nonnull em, const evm_change_t* _Nonnull chg)
{
    switch (chg->op) {
        case EVM_OP_ADD:
            if ((chg->flags & ~EVM_FLAG_ONESHOT) != 0) {
                return EINVAL;
            }

            switch (chg->type) {
                case EVM_SRC_FD:
                    return HandlerTable_MonitorDescriptor(&pp->HandlerTable, em, chg);

                case EVM_SRC_PROC:
                case EVM_SRC_CHILD:
                    if (chg->events != 0 || chg->min_read != 0 || chg->min_write != 0) {
                        return EINVAL;
                    }

                    return (chg->type == EVM_SRC_PROC)
                        ? Process_MonitorEvent(pp, em, chg)
                        : ProcessManager_MonitorChild(gProcessManager, pp, em, chg);

                default:
                    return EINVAL;
            }

        case EVM_OP_REMOVE:
            return EventMonitor_RemoveRegistration(em, chg->type, chg->id);

        case EVM_OP_ENABLE:
            return EventMonitor_EnableRegistration(em, chg->type, chg->id);

        default:
            return EINVAL;
    }
}

SYSCALL_4(evm_cntl, int d, const evm_change_t* _Nonnull changes, size_t count, size_t* _Nonnull pOutCount)
{
    decl_try_err();
    const evm_change_t* changes = pa->changes;
    const size_t count = pa->count;
    HandlerRef hnd;
    size_t i = 0;

    err = _copy_monitor(vp->proc, pa->d, &hnd);
    if (err != EOK) {
        return err;
    }

    while (i < count) {
        // Another vcpu could change it while we're using it
        const evm_change_t chg = changes[i];

        err = _apply_change(vp->proc, EventMonitorHandler_GetMonitor(hnd), &chg);
        if (err != EOK) {
            break;
        }
        i++;
    }
    Object_Release(hnd);

    if (i > 0) {
        // The caller sees from the count that a change has failed
        err = EOK;
    }
    *(pa->pOutCount) = i;
    return err;
}

SYSCALL_8(evm_wait, int d, evm_event_t* _Nonnull events, size_t max_events, sigset_t sigs, sigset_t* _Nullable out_sigs, int flags, const nanotime_t* _Nullable wtp, size_t* _Nonnull pOutCount)
{
    decl_try_err();
    const size_t max_events = pa->max_events;
    const sigset_t sigs = pa->sigs;
    sigset_t* out_sigs = pa->out_sigs;
    HandlerRef hnd;
    ticks_t deadline;
    size_t count;
    sigset_t rsigs;

    // A signal would get lost if the caller doesn't want to know about it
    if (max_events == 0 || (sigs & SIGSET_PRIVILEGED) != 0 || (sigs != 0 && out_sigs == NULL)) {
        return EINVAL;
    }
    if ((err = syscall_calc_deadline(pa->flags, pa->wtp, &deadline)) != EOK) {
        return err;
    }

    err = _copy_monitor(vp->proc, pa->d, &hnd);
    if (err != EOK) {
        return err;
    }

    err = EventMonitor_Wait(EventMonitorHandler_GetMonitor(hnd), pa->events, max_events, sigs, deadline, &count, &rsigs);
    Object_Release(hnd);

    if (err == EOK) {
        *(pa->pOutCount) = count;
        if (out_sigs) {
            *out_sigs = rsigs;
        }
    }
    return err;
}

SYSCALL_4(evm_post, int d, int id, intptr_t arg0, intptr_t arg1)
{
    decl_try_err();
    HandlerRef hnd;

    err = _copy_monitor(vp->proc, pa->d, &hnd);
    if (err == EOK) {
        err = EventMonitor_PostCustomEvent(EventMonitorHandler_GetMonitor(hnd), pa->id, pa->arg0, pa->arg1);
        Object_Release(hnd);
    }
    return err;
}
