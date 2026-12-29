// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Interrupt.h"
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>


void Interrupt_Init(Interrupt* _Nonnull self)
{
    self->monitor = -1;
    self->isRaised = false;
}

void Interrupt_Deinit(Interrupt* _Nonnull self)
{
    Interrupt_DestroyMonitor(self);
}

int Interrupt_CreateMonitor(Interrupt* _Nonnull self)
{
    self->monitor = evm_create(0);
    return (self->monitor != -1) ? 0 : -1;
}

void Interrupt_DestroyMonitor(Interrupt* _Nonnull self)
{
    if (self->monitor != -1) {
        (void)fd_close(self->monitor);
        self->monitor = -1;
    }
}

// Returns true if an event has arrived before the time 'dur' is over. This consumes the
// event. So the caller has to remember it in 'isRaised'.
static bool wait_for_event(Interrupt* _Nonnull self, const nanotime_t* _Nonnull dur)
{
    evm_event_t evts[2];

    return (evm_wait(self->monitor, evts, 2, 0, NULL, 0, dur) > 0) ? true : false;
}

bool Interrupt_IsRaised(Interrupt* _Nonnull self)
{
    if (!self->isRaised && self->monitor != -1) {
        self->isRaised = wait_for_event(self, &NANOTIME_ZERO);
    }
    return self->isRaised;
}

void Interrupt_Raise(Interrupt* _Nonnull self)
{
    self->isRaised = true;
}

void Interrupt_Clear(Interrupt* _Nonnull self)
{
    if (self->monitor != -1) {
        while (wait_for_event(self, &NANOTIME_ZERO)) {
        }
    }

    self->isRaised = false;
}

void Interrupt_Sleep(Interrupt* _Nonnull self, const nanotime_t* _Nonnull dur)
{
    if (self->monitor == -1) {
        (void)clock_sleep(CLOCK_MONOTONIC, 0, dur);
    }
    else if (!self->isRaised && wait_for_event(self, dur)) {
        self->isRaised = true;
    }
}
