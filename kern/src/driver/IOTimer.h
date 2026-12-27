// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IOTimer_h
#define IOTimer_h

#include <stdbool.h>
#include <ext/nanotime.h>
#include <kern/errno.h>


// A one-shot timer for drivers and other parts of the kernel. All timers share a
// single high-priority vcpu which executes the callbacks. A callback must be short
// and it must not block for a longer time because it delays all other timers. Most
// callbacks should just wake up or signal the vcpu of their driver.
//
// No lock of the timer service is held while a callback is executing. So it is fine
// to schedule a timer while holding a lock that its callback takes.
struct IOTimer;
typedef struct IOTimer* IOTimerRef;

typedef void (*IOTimerFunc)(void* _Nullable context);


// Starts the timer service. Called once at boot time.
extern errno_t IOTimer_StartService(void);


// Creates a timer. The timer does nothing until it is scheduled.
extern errno_t IOTimer_Create(IOTimerFunc _Nonnull func, void* _Nullable context, IOTimerRef _Nullable * _Nonnull pOutSelf);

// Cancels the timer and frees it. The same restrictions as for IOTimer_Cancel()
// apply.
extern void IOTimer_Destroy(IOTimerRef _Nullable self);

// Schedules the timer such that its callback is executed once the monotonic clock
// has reached 'deadline'. Moves the timer to the new deadline if it is already
// scheduled. Can't fail. May be called from the callback of the timer.
extern void IOTimer_Schedule(IOTimerRef _Nonnull self, const nanotime_t* _Nonnull deadline);

// Cancels the timer. Waits for the callback to finish if it is executing right now.
// Returns true if the timer was scheduled. Must not be called from a callback or
// while holding a lock that the callback of the timer takes.
extern bool IOTimer_Cancel(IOTimerRef _Nonnull self);

#endif /* IOTimer_h */
