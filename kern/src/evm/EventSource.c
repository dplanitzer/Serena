// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "EventMonitor.h"
#include <assert.h>
#include <kpi/fd.h>
#include <sched/sched.h>


void EventSource_Init(EventSource* _Nonnull self)
{
    self->observers = DEQUE_INIT;
}

void EventSource_Deinit(EventSource* _Nonnull self)
{
    assert(deque_empty(&self->observers));
}

// Note that it is safe to look at the list without disabling preemption first: the
// state of a source is checked after a new observer was added to the list. So a new
// observer doesn't miss anything if we don't see it here.

void EventSource_Post(EventSource* _Nonnull self, int pri_boost)
{
    if (deque_empty(&self->observers)) {
        return;
    }

    const int sps = preempt_disable();
    deque_for_each(&self->observers, EventRegistration, it,
        EventMonitor_PostRegistration_np(it->monitor, it, pri_boost);
    )
    preempt_restore(sps);
}

void EventSource_PostReadable(EventSource* _Nonnull self, size_t nbytes, int pri_boost)
{
    if (deque_empty(&self->observers)) {
        return;
    }

    const int sps = preempt_disable();
    deque_for_each(&self->observers, EventRegistration, it,
        if ((it->events & FD_EVT_READABLE) != 0 && nbytes >= it->min_read) {
            EventMonitor_PostRegistration_np(it->monitor, it, pri_boost);
        }
    )
    preempt_restore(sps);
}

void EventSource_PostWritable(EventSource* _Nonnull self, size_t nbytes, int pri_boost)
{
    if (deque_empty(&self->observers)) {
        return;
    }

    const int sps = preempt_disable();
    deque_for_each(&self->observers, EventRegistration, it,
        if ((it->events & FD_EVT_WRITABLE) != 0 && nbytes >= it->min_write) {
            EventMonitor_PostRegistration_np(it->monitor, it, pri_boost);
        }
    )
    preempt_restore(sps);
}

bool EventSource_Signal(EventSource* _Nonnull self, int id)
{
    bool hasObserver = false;
    const int sps = preempt_disable();

    deque_for_each(&self->observers, EventRegistration, it,
        if (it->id == id) {
            it->flags |= EVR_FLAG_SIGNALED;
            EventMonitor_PostRegistration_np(it->monitor, it, 0);
            hasObserver = true;
        }
    )
    preempt_restore(sps);

    return hasObserver;
}

bool EventRegistration_TakeSignal(EventRegistration* _Nonnull self)
{
    const int sps = preempt_disable();
    const bool isSignaled = (self->flags & EVR_FLAG_SIGNALED) != 0;

    self->flags &= ~EVR_FLAG_SIGNALED;
    preempt_restore(sps);

    return isSignaled;
}
