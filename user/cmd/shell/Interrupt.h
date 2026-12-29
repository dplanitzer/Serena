// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Interrupt_h
#define Interrupt_h

#include <_cmndef.h>
#include <stdbool.h>
#include <ext/nanotime.h>


// Tells a VM that it should stop what it is doing. Every VM has its own interrupt. Only the
// vcpu that runs the VM may call the functions below.
//
// The event monitor receives the events that raise the interrupt. The user of the interrupt
// decides which ones these are and registers them. E.g. Ctrl-C raises the interrupt of the VM
// that executes the lines which the user enters. See Foreground.h.
typedef struct Interrupt {
    int     monitor;        // Any event raises the interrupt. -1 if there is no event source
    bool    isRaised;
} Interrupt;

// Initializes an interrupt without an event source.
extern void Interrupt_Init(Interrupt* _Nonnull self);
extern void Interrupt_Deinit(Interrupt* _Nonnull self);

// Creates the event monitor. Returns 0 on success and -1 with errno set on failure.
extern int Interrupt_CreateMonitor(Interrupt* _Nonnull self);

// Closes the event monitor.
extern void Interrupt_DestroyMonitor(Interrupt* _Nonnull self);

// True if the VM should stop. Stays true until the interrupt is cleared.
extern bool Interrupt_IsRaised(Interrupt* _Nonnull self);

// Acts as if an event had arrived.
extern void Interrupt_Raise(Interrupt* _Nonnull self);

// Forgets about the interrupt and all events that have already arrived.
extern void Interrupt_Clear(Interrupt* _Nonnull self);

// Sleeps for the duration 'dur'. An interrupt ends the sleep early.
extern void Interrupt_Sleep(Interrupt* _Nonnull self, const nanotime_t* _Nonnull dur);

#endif  /* Interrupt_h */
