// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Interrupt.h"
#include <serena/clock.h>
#include <serena/evm.h>
#include <serena/fd.h>
#include <serena/proc_event.h>
#include <serena/process.h>

// A VM checks for itself why it was woken up. So it doesn't matter if the queue overflows
#define WAKEUP_CAPACITY 4

static bool is_suspended(const InterruptProcess* _Nonnull proc);


void Interrupt_Init(Interrupt* _Nonnull self)
{
    self->monitor = -1;
    self->hasProcEvents = false;
    self->isSuspended = false;
    self->wasSeenSuspended = false;
    self->isWaiting = false;
    self->isCommandSuspended = false;
    self->observer = -1;
    self->processes = NULL;
    atomic_init(&self->level, kInterrupt_None);
    (void)mtx_init(&self->mutex, mtx_plain);
}

void Interrupt_Deinit(Interrupt* _Nonnull self)
{
    Interrupt_DestroyMonitor(self);
    mtx_destroy(&self->mutex);
}

int Interrupt_CreateMonitor(Interrupt* _Nonnull self)
{
    if (self->monitor == -1) {
        self->monitor = evm_create(WAKEUP_CAPACITY);
    }
    return (self->monitor != -1) ? 0 : -1;
}

void Interrupt_DestroyMonitor(Interrupt* _Nonnull self)
{
    if (self->monitor != -1) {
        (void)fd_close(self->monitor);
        self->monitor = -1;
        self->hasProcEvents = false;
    }
}

// Returns false on a timeout. This consumes the events.
static bool pick_up_events(Interrupt* _Nonnull self, int flags, const nanotime_t* _Nullable wtp)
{
    evm_event_t evts[WAKEUP_CAPACITY];
    const int n = evm_wait(self->monitor, evts, WAKEUP_CAPACITY, 0, NULL, flags, wtp);

    for (int i = 0; i < n; i++) {
        // The other events only have to be registered. See Foreground_Init()
        if (evts[i].type == EVM_SRC_PROC && (evts[i].id == PROC_EVT_INTERRUPT || evts[i].id == PROC_EVT_QUIT)) {
            Interrupt_Raise(self);
        }
    }
    return (n > 0) ? true : false;
}

bool Interrupt_WasRaised(Interrupt* _Nonnull self)
{
    return (atomic_int_load(&self->level) != kInterrupt_None) ? true : false;
}

bool Interrupt_IsRaised(Interrupt* _Nonnull self)
{
    if (self->hasProcEvents && !Interrupt_WasRaised(self)) {
        (void)pick_up_events(self, 0, &NANOTIME_ZERO);
    }
    return Interrupt_WasRaised(self);
}

void Interrupt_Raise(Interrupt* _Nonnull self)
{
    int expected = kInterrupt_None;

    (void)atomic_int_compare_exchange_strong(&self->level, &expected, kInterrupt_Raised);
}

void Interrupt_Clear(Interrupt* _Nonnull self)
{
    if (self->monitor != -1) {
        while (pick_up_events(self, 0, &NANOTIME_ZERO)) {
        }
    }

    atomic_int_store(&self->level, kInterrupt_None);
}

bool Interrupt_Wait(Interrupt* _Nonnull self, const nanotime_t* _Nullable deadline)
{
    return pick_up_events(self, TIMER_ABSTIME, deadline);
}

void Interrupt_Sleep(Interrupt* _Nonnull self, const nanotime_t* _Nonnull dur)
{
    nanotime_t now, deadline;

    if (self->monitor == -1) {
        (void)clock_sleep(CLOCK_MONOTONIC, 0, dur);
        return;
    }

    (void)clock_time(CLOCK_MONOTONIC, &now);
    nanotime_add(&deadline, &now, dur);
    while (!Interrupt_WasRaised(self) && Interrupt_Wait(self, &deadline)) {
        // A background command may have woken us up
    }
}


// The caller has to hold the lock. The observer may close its monitor after we have dropped it
static void wake_up_observer(const Interrupt* _Nonnull self)
{
    if (self->observer != -1) {
        Interrupt_WakeUp(self->observer);
    }
}

static void stop_process(pid_t pid, int level)
{
    // The process may already be gone
    if (level == kInterrupt_Forced) {
        (void)proc_terminate(pid);
    }
    else {
        (void)proc_sendevent(PROC_TARGET_PROCESS, pid, PROC_EVT_QUIT);
    }
}

// The command may be a script that has started other commands. So the event goes to all of them
static void send_job_event(const InterruptProcess* _Nonnull proc, int event)
{
    if (proc->pgrp != 0) {
        (void)proc_sendevent(PROC_TARGET_GROUP, proc->pgrp, event);
    }
    else {
        (void)proc_sendevent(PROC_TARGET_PROCESS, proc->pid, event);
    }
}

void Interrupt_AddProcess(Interrupt* _Nonnull self, InterruptProcess* _Nonnull proc, pid_t pid, pid_t pgrp)
{
    (void)mtx_lock(&self->mutex);
    proc->pid = pid;
    proc->pgrp = pgrp;
    proc->next = self->processes;
    self->processes = proc;

    const int level = atomic_int_load(&self->level);
    if (level != kInterrupt_None) {
        stop_process(pid, level);
    }
    else if (self->isSuspended) {
        send_job_event(proc, PROC_EVT_SUSPEND);
        self->wasSeenSuspended = is_suspended(proc);
    }
    wake_up_observer(self);
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_RemoveProcess(Interrupt* _Nonnull self, InterruptProcess* _Nonnull proc)
{
    (void)mtx_lock(&self->mutex);
    InterruptProcess** pp = &self->processes;

    while (*pp && *pp != proc) {
        pp = &(*pp)->next;
    }
    if (*pp) {
        *pp = proc->next;
    }
    wake_up_observer(self);
    (void)mtx_unlock(&self->mutex);
}

// Returns the run state of the command. A command that is already gone counts as terminated.
static int get_run_state(const InterruptProcess* _Nonnull proc)
{
    proc_basic_info_t info;

    return (proc_info(proc->pid, PROC_INFO_BASIC, &info) == 0) ? info.run_state : PROC_STATE_TERMINATED;
}

static bool is_suspended(const InterruptProcess* _Nonnull proc)
{
    return (get_run_state(proc) == PROC_STATE_SUSPENDED) ? true : false;
}

void Interrupt_ResumeSuspended(Interrupt* _Nonnull self, pid_t pgrp)
{
    (void)mtx_lock(&self->mutex);
    for (const InterruptProcess* proc = self->processes; proc; proc = proc->next) {
        if (proc->pgrp == pgrp && is_suspended(proc)) {
            // This resumes the whole group
            send_job_event(proc, PROC_EVT_RESUME);
        }
    }
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_Stop(Interrupt* _Nonnull self, bool isForced)
{
    const int level = (isForced) ? kInterrupt_Forced : kInterrupt_Raised;

    (void)mtx_lock(&self->mutex);
    atomic_int_store(&self->level, level);
    for (const InterruptProcess* proc = self->processes; proc; proc = proc->next) {
        stop_process(proc->pid, level);
        if (self->isSuspended) {
            // It would not be able to react to the event otherwise
            send_job_event(proc, PROC_EVT_RESUME);
        }
    }
    self->isSuspended = false;
    self->wasSeenSuspended = false;
    self->isCommandSuspended = false;
    (void)mtx_unlock(&self->mutex);

    Interrupt_WakeUp(self->monitor);
}

void Interrupt_SetSuspended(Interrupt* _Nonnull self, bool isSuspended)
{
    (void)mtx_lock(&self->mutex);
    if (self->isSuspended != isSuspended) {
        self->isSuspended = isSuspended;
        self->isCommandSuspended = false;

        for (const InterruptProcess* proc = self->processes; proc; proc = proc->next) {
            send_job_event(proc, (isSuspended) ? PROC_EVT_SUSPEND : PROC_EVT_RESUME);
        }
        // A command that handles the event may suspend itself later
        self->wasSeenSuspended = false;
        for (const InterruptProcess* proc = self->processes; isSuspended && proc; proc = proc->next) {
            if (is_suspended(proc)) {
                self->wasSeenSuspended = true;
                break;
            }
        }
    }
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_AcceptSuspension(Interrupt* _Nonnull self)
{
    (void)mtx_lock(&self->mutex);
    self->isSuspended = true;
    self->wasSeenSuspended = true;
    self->isCommandSuspended = false;
    (void)mtx_unlock(&self->mutex);
}

bool Interrupt_CheckSuspension(Interrupt* _Nonnull self)
{
    bool hasRunning = false;
    bool hasSuspended = false;

    (void)mtx_lock(&self->mutex);
    if (self->isSuspended) {
        for (const InterruptProcess* proc = self->processes; proc; proc = proc->next) {
            const int state = get_run_state(proc);

            if (state == PROC_STATE_SUSPENDED) {
                hasSuspended = true;
            }
            else if (state == PROC_STATE_RUNNING) {
                hasRunning = true;
            }
        }

        if (hasSuspended) {
            self->wasSeenSuspended = true;
        }
        else if (hasRunning && self->wasSeenSuspended) {
            self->isSuspended = false;
            self->wasSeenSuspended = false;
        }
    }
    const bool isSuspended = self->isSuspended;
    (void)mtx_unlock(&self->mutex);

    return isSuspended;
}

void Interrupt_SetWaiting(Interrupt* _Nonnull self, bool isWaiting)
{
    (void)mtx_lock(&self->mutex);
    self->isWaiting = isWaiting;
    wake_up_observer(self);
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_SetCommandSuspended(Interrupt* _Nonnull self, bool isCommandSuspended)
{
    (void)mtx_lock(&self->mutex);
    self->isCommandSuspended = isCommandSuspended;
    wake_up_observer(self);
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_SetObserver(Interrupt* _Nonnull self, int monitor)
{
    (void)mtx_lock(&self->mutex);
    self->observer = monitor;
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_GetState(Interrupt* _Nonnull self, InterruptState* _Nonnull state)
{
    (void)mtx_lock(&self->mutex);
    // All commands of a pipe are in the same group
    state->pgrp = (self->processes) ? self->processes->pgrp : 0;
    state->isWaiting = self->isWaiting;
    // 'isCommandSuspended' may be out of date if the commands have just been resumed
    state->isCommandSuspended = false;
    if (self->isCommandSuspended && !self->isSuspended) {
        for (const InterruptProcess* proc = self->processes; proc; proc = proc->next) {
            if (is_suspended(proc)) {
                state->isCommandSuspended = true;
                break;
            }
        }
    }
    (void)mtx_unlock(&self->mutex);
}

void Interrupt_WakeUp(int monitor)
{
    // It doesn't need another wake up if the queue is full
    (void)evm_post(monitor, 0, 0, 0);
}
