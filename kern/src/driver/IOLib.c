// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IOLib.h"
#include "IORegistry.h"
#include "IOTimer.h"
#include <sched/sched.h>
#include <ext/nanotime.h>
#include <hal/clock.h>
#include <sched/waitqueue.h>
#include <kern/devfs.h>
#include <process/kerneld.h>
#include <driver/hid/IOHIDManager.h>

#ifdef MACHINE_AMIGA
#include <driver/hw/m68k-amiga/AmiExpert.h>
#else
#error "unknown platform"
#endif


static struct waitqueue g_sleep_wq; // VPs which block in a delay_xx() call wait on this wait queue


errno_t IOInit(void)
{
    decl_try_err();
    IODriverRef dp;
    Class* pcls;

    wq_init(&g_sleep_wq);
    try(IOTimer_StartService());


    // Create devfs and the I/O registry
    try(devfs_init());
    IORegistry_Init();


    // The HID manager has to exist before the platform expert creates the first
    // HID device. HID devices signal the HID manager from their interrupt handlers
    try(IOHIDManager_Create(&gIOHIDManager));
    try(IOHIDManager_Start(gIOHIDManager));


#ifdef MACHINE_AMIGA
    pcls = class(AmiExpert);
#else
    abort();
#endif

    // Platform expert
    try(IOPlatformExpert_Create(pcls, &dp));
    try(IODriver_Launch(dp, NULL));
    gIOPlatformExpert = (IOPlatformExpertRef)dp;

catch:
    return err;
}

void IODelay(useconds_t us)
{
    nanotime_t ts, now, abs_deadline;

    nanotime_from_us(&ts, us);
    clock_gettime_hires(g_mono_clock, &now);
    nanotime_add(&abs_deadline, &now, &ts);

    while (nanotime_lt(&now, &abs_deadline)) {
        clock_gettime_hires(g_mono_clock, &now);
    }
}

void IOSleep(mseconds_t ms)
{
    nanotime_t ts;

    nanotime_from_ms(&ts, ms);
    const ticks_t deadline = wq_calc_deadline(g_mono_clock, 0, &ts);
    const int sps = preempt_disable();
    wq_wait_np(&g_sleep_wq, deadline);
    preempt_restore(sps);
}

errno_t IOAcquireVirtualProcessor(vcpu_func_t _Nonnull func, void* _Nullable arg, int qos, int priority, unsigned int flags, vcpu_t _Nullable * _Nullable pOutVp)
{
    decl_try_err();
    vcpu_attr_t attr;
    vcpu_t vp;

    attr.version = sizeof(vcpu_attr_t);
    attr.stack_size = 0;
    attr.group_id = VCPUID_DEFAULT_GROUP;
    attr.policy.version = sizeof(vcpu_policy_t);
    attr.policy.qos.grade = qos;
    attr.policy.qos.priority = priority;
    attr.flags = 0;

    err = Process_AcquireVirtualProcessor(gKernelProcess, func, arg, &attr, 0, &vp, NULL);
    if (err == EOK) {
        // The new vcpu may access '*pOutVp'. So set it before the vcpu starts to
        // run. That's why we don't use _VCPU_RESUMED
        if (pOutVp) {
            *pOutVp = vp;
        }

        if ((flags & IO_ACQUIRE_RESUMED) == IO_ACQUIRE_RESUMED) {
            IOResumeVirtualProcessor(vp);
        }
    }

    return err;
}

void IOResumeVirtualProcessor(vcpu_t _Nonnull vcpu)
{
    vcpu_resume(vcpu, false);
}
