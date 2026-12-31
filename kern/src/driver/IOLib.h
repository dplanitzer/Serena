// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IOLib_h
#define IOLib_h

#include <kern/errno.h>
#include <kpi/nanotime.h>
#include <kpi/vcpu.h>

extern errno_t IOInit(void);

// Blocks the caller for at least 'us' microseconds. The wait is implemented as
// a cpu spin operation. Consequently only use this function for very short waits
// where it is important that only a small amount of overhead is added to the
// specified waiting time. 
extern void IODelay(useconds_t us);

// Blocks the caller for at least 'ms' milliseconds. The wait is implemented as
// a true idle wait. Consequently the wait may be up to a few milliseconds longer
// than what was specified. This is the preferred way to wait.
extern void IOSleep(mseconds_t ms);


// Resume the new virtual processor before IOAcquireVirtualProcessor() returns.
#define IO_ACQUIRE_RESUMED  1

// Acquires a virtual processor for IO work. 'qos' is the quality of service
// level, 'priority' is the priority, 'func' the function that will be invoked
// on the acquired vcpu and 'arg' is the argument that will be passed to the
// new vcpu. The virtual processor will be relinquished when 'func' returns.
//
// The new vcpu is suspended by default and you have to call IOResumeVirtualProcessor()
// to start it. Pass IO_ACQUIRE_RESUMED in 'flags' to start it right away. Only do this
// if the data on which the vcpu depends is already initialized. '*pOutVp' is set
// before the vcpu starts to run. 'pOutVp' may only be NULL if IO_ACQUIRE_RESUMED is
// passed since there would be no way to resume the vcpu otherwise.
extern errno_t IOAcquireVirtualProcessor(vcpu_func_t _Nonnull func, void* _Nullable arg, int qos, int priority, unsigned int flags, vcpu_t _Nullable * _Nullable pOutVp);

// Resume the I/O virtual processor 'vcpu'. Call this function on a virtual processor
// that was acquired without IO_ACQUIRE_RESUMED after you've finished initializing the
// data on which the vcpu will depend.
extern void IOResumeVirtualProcessor(vcpu_t _Nonnull vcpu);

#endif /* IOLib_h */
