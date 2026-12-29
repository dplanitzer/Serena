// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Interrupt_h
#define Interrupt_h

#include <_cmndef.h>
#include <stdbool.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>
#include <serena/mtx.h>
#include <serena/types.h>


// An external command that is stopped together with its VM
typedef struct InterruptProcess {
    struct InterruptProcess* _Nullable  next;
    pid_t                               pid;
    pid_t                               pgrp;   // 0 if the command is in the process group of the shell
} InterruptProcess;


// Tells a VM that it should stop what it is doing. Every VM has its own interrupt. Only the
// vcpu that runs the VM may call the functions below, except for Interrupt_Stop(),
// Interrupt_SetPaused() and Interrupt_WakeUp().
//
// There are two ways to raise an interrupt:
// - the user presses Ctrl-C. The event monitor of the interrupt receives the process event.
//   This only applies to the VM that executes the lines which the user enters. See Foreground.h
// - another VM calls Interrupt_Stop(). This is how the commands in the background are stopped
//
// The event monitor also wakes up a VM that waits for its background commands.
typedef struct Interrupt {
    int                             monitor;            // -1 if nobody is able to wake up this VM
    bool                            hasProcEvents;      // The monitor receives process events. Each one raises the interrupt
    atomic_int                      level;              // One of kInterrupt_XXX
    bool                            isPaused;           // External commands are stopped until this is false again. See Interrupt_SetPaused()
    mtx_t                           mutex;              // Protects 'processes' and 'isPaused'
    InterruptProcess* _Nullable     processes;
} Interrupt;

enum {
    kInterrupt_None = 0,
    kInterrupt_Raised,
    kInterrupt_Forced           // External commands are terminated and not just asked to quit
};


// Initializes an interrupt without an event monitor.
extern void Interrupt_Init(Interrupt* _Nonnull self);
extern void Interrupt_Deinit(Interrupt* _Nonnull self);

// Creates the event monitor. Does nothing if it already exists. Returns 0 on success and -1
// with errno set on failure.
extern int Interrupt_CreateMonitor(Interrupt* _Nonnull self);

// Closes the event monitor.
extern void Interrupt_DestroyMonitor(Interrupt* _Nonnull self);

// True if the VM should stop. Stays true until the interrupt is cleared. This picks up the
// pending events. So don't call it between checking a condition and Interrupt_Wait(). Use
// Interrupt_WasRaised() there, which only knows about the events that were already picked up.
extern bool Interrupt_IsRaised(Interrupt* _Nonnull self);
extern bool Interrupt_WasRaised(Interrupt* _Nonnull self);

// Acts as if an event had arrived.
extern void Interrupt_Raise(Interrupt* _Nonnull self);

// Forgets about the interrupt and all events that have already arrived.
extern void Interrupt_Clear(Interrupt* _Nonnull self);

// Waits until an event arrives, somebody wakes us up or the absolute time 'deadline' is
// reached. NULL means no deadline. Returns false if there was no event. The interrupt must
// have an event monitor.
extern bool Interrupt_Wait(Interrupt* _Nonnull self, const nanotime_t* _Nullable deadline);

// Sleeps for the duration 'dur'. An interrupt ends the sleep early.
extern void Interrupt_Sleep(Interrupt* _Nonnull self, const nanotime_t* _Nonnull dur);

// Adds and removes a running external command. A command that is added while the
// interrupt is raised is stopped right away.
extern void Interrupt_AddProcess(Interrupt* _Nonnull self, InterruptProcess* _Nonnull proc, pid_t pid, pid_t pgrp);
extern void Interrupt_RemoveProcess(Interrupt* _Nonnull self, InterruptProcess* _Nonnull proc);

// Raises the interrupt and asks all external commands to quit. Terminates them if 'isForced'
// is true. Any vcpu may call this.
extern void Interrupt_Stop(Interrupt* _Nonnull self, bool isForced);

// Stops all external commands for the time being, or lets them continue. This includes the
// processes that belong to their process groups and commands that are added later. The VM itself
// doesn't stop. Interrupt_Stop() ends the pause. Only the vcpu that owns the job may call this.
extern void Interrupt_SetPaused(Interrupt* _Nonnull self, bool isPaused);

// Wakes up the VM whose interrupt has the event monitor 'monitor'. Any vcpu may call this.
extern void Interrupt_WakeUp(int monitor);

#endif  /* Interrupt_h */
