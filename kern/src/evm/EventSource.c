// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "EventMonitor.h"
#include <assert.h>
#include <sched/sched.h>


void EventSource_Init(EventSource* _Nonnull self)
{
    self->observers = DEQUE_INIT;
}

void EventSource_Deinit(EventSource* _Nonnull self)
{
    assert(deque_empty(&self->observers));
}

void EventSource_Post(EventSource* _Nonnull self)
{
    const int sps = preempt_disable();

    deque_for_each(&self->observers, EventRegistration, it,
        EventMonitor_PostRegistration_np(it->monitor, it);
    )
    preempt_restore(sps);
}
