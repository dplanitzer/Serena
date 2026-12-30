// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include "ProcessManager.h"
#include <evm/EventMonitor.h>
#include <kpi/proc_event.h>


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Process Control
////////////////////////////////////////////////////////////////////////////////

void Process_Control(ProcessRef _Nonnull self, int op)
{
    switch (op) {
        case kProcessControl_Terminate:
            Process_TriggerTermination(self, PROC_REASON_FORCED, 0);
            break;

        case kProcessControl_Suspend:
            Process_Suspend(self, PROC_REASON_FORCED, 0, true);
            break;

        case kProcessControl_Resume:
            (void)EventSource_Signal(&self->evt_source, PROC_EVT_RESUME);
            Process_Resume(self, PROC_REASON_FORCED, 0, true);
            break;

        default:
            break;
    }
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Process Events
////////////////////////////////////////////////////////////////////////////////

void Process_ReceiveEvent(ProcessRef _Nonnull self, int event)
{
    const bool isRegistered = EventSource_Signal(&self->evt_source, event);

    if (event == PROC_EVT_RESUME) {
        // A suspended process wouldn't be able to pick up the event
        Process_Resume(self, PROC_REASON_EVENT, event, true);
        return;
    }
    if (isRegistered) {
        return;
    }


    // Default action
    switch (event) {
        case PROC_EVT_INTERRUPT:
        case PROC_EVT_QUIT:
        case PROC_EVT_CPU_LIMIT:
            Process_TriggerTermination(self, PROC_REASON_EVENT, event);
            break;

        case PROC_EVT_SUSPEND:
        case PROC_EVT_BKG_READ:
        case PROC_EVT_BKG_WRITE:
            Process_Suspend(self, PROC_REASON_EVENT, event, true);
            break;

        default:
            // Ignore the event
            break;
    }
}


// Only a vcpu of the process can wait on one of its monitors. Thus the process can't
// go away while its event source is checked.
static void _evt_retain(void* _Nonnull object)
{
}

static void _evt_release(void* _Nonnull object)
{
}

static bool _evt_query(void* _Nonnull object, EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    return EventRegistration_TakeSignal(reg);
}

static const EventSourceMethods g_evt_methods = {
    _evt_retain,
    _evt_release,
    _evt_query
};

errno_t Process_MonitorEvent(ProcessRef _Nonnull self, struct EventMonitor* _Nonnull monitor, const struct evm_change* _Nonnull chg)
{
    if (chg->id < PROC_EVT_MIN || chg->id > PROC_EVT_MAX) {
        return EINVAL;
    }

    return EventMonitor_AddRegistration(monitor, chg, &self->evt_source, &g_evt_methods, self);
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Child State
////////////////////////////////////////////////////////////////////////////////

static void _state_retain(void* _Nonnull object)
{
    Process_Retain(object);
}

static void _state_release(void* _Nonnull object)
{
    Process_Release(object);
}

static bool _state_query(void* _Nonnull object, EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    ProcessRef cp = object;

    mtx_lock(&cp->mtx);
    const bool hasChange = (cp->run_state_reason.reason != _PROC_REASON_NONE);
    mtx_unlock(&cp->mtx);

    return hasChange;
}

const EventSourceMethods g_process_state_methods = {
    _state_retain,
    _state_release,
    _state_query
};
