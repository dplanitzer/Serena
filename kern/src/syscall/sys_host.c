// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <hal/clock.h>
#include <hal/sched.h>
#include <hal/sys_desc.h>
#include <kern/sigset.h>
#include <kpi/host.h>
#include <driver/IOPlatformExpert.h>
#include <filemanager/FilesystemManager.h>
#include <process/ProcessManager.h>
#include <sched/waitqueue.h>
#include <sched/vcpu_pool.h>
#include <security/perm_check.h>


SYSCALL_2(host_info, int flavor, host_info_ref _Nonnull info)
{
    decl_try_err();

    switch (pa->flavor) {
        case HOST_INFO_BASIC: {
            host_basic_info_t* ip = pa->info;

            ip->cpu_type = g_sys_desc->cpu_type;
            ip->cpu_subtype = g_sys_desc->cpu_subtype;
            ip->physical_cpu_count = 1;     //XXX hardcoded to a single CPU for now
            ip->physical_max_cpu_count = 1;
            ip->logical_cpu_count = 1;
            ip->logical_max_cpu_count = 1;
            ip->phys_mem_size = IOPlatformExpert_GetPhysicalMemorySize(gIOPlatformExpert);
            ip->page_size = CPU_PAGE_SIZE;
            break;
        }

        case HOST_INFO_RESCOUNTS: {
            host_rescounts_info_t* ip = pa->info;

            ip->proc_count = ProcessManager_GetProcessCount(gProcessManager);
            ip->vcpu_pool_size = vcpu_pool_size(g_vcpu_pool);
            ip->fs_count = FilesystemManager_GetFilesystemCount(gFilesystemManager);
            break;
        }

        default:
            err = EINVAL;
            break;
    }

    return err;
}

SYSCALL_2(host_processes, pid_t* _Nonnull buf, size_t bufSize)
{
    int hasMore;
    const errno_t err = ProcessManager_GetProcessIds(gProcessManager, pa->buf, pa->bufSize, &hasMore);

    return syscall_result(err, hasMore);
}

SYSCALL_2(host_filesystems, fsid_t* _Nonnull buf, size_t bufSize)
{
    int hasMore;
    const errno_t err = FilesystemManager_GetFilesystemIds(gFilesystemManager, pa->buf, pa->bufSize, &hasMore);

    return syscall_result(err, hasMore);
}

//XXX hardcoded to a single CPU for now
SYSCALL_2(host_cpus, cpuid_t* _Nonnull buf, size_t bufSize)
{
    // Min is 2 because there is at least one CPU (the one executing this code)
    // + the trailing 0
    if (pa->bufSize < 2) {
        return -ERANGE;
    }

    pa->buf[0] = 1;
    pa->buf[1] = 0;

    // There are no more CPUs
    return 0;
}

//XXX hardcoded to a single CPU for now
SYSCALL_3(cpu_info, cpuid_t cpuid, int flavor, cpu_info_ref _Nonnull info)
{
    decl_try_err();

    // The only CPU has the id 1 (see host_cpus)
    if (pa->cpuid != 1) {
        return EINVAL;
    }

    switch (pa->flavor) {
        case CPU_INFO_BASIC: {
            cpu_basic_info_t* ip = pa->info;

            ip->cpu_type = g_sys_desc->cpu_type;
            ip->cpu_subtype = g_sys_desc->cpu_subtype;
            ip->physical_cpuid = 1;
            ip->pkgid = 1;
            break;
        }

        case CPU_INFO_UTILIZATION: {
            cpu_utilization_info_t* ip = pa->info;

            clock_ticks2time(g_mono_clock, g_sched->usr_ticks, &ip->user_time);
            clock_ticks2time(g_mono_clock, g_sched->sys_ticks, &ip->system_time);
            clock_ticks2time(g_mono_clock, g_sched->idle_ticks, &ip->idle_time);
            break;
        }

        default:
            err = EINVAL;
            break;
    }

    return err;
}

// Only returns if the caller isn't allowed to shut down the machine. There's no way back
// after the permission check. Filesystems should have been synced before this is called.
SYSCALL_1(host_shutdown, int flags)
{
    decl_try_err();
    ProcessRef pp = vp->proc;

    err = perm_check_host_shutdown(pp->pid);
    if (err != EOK) {
        return err;
    }


    // XXX 'flags' is ignored for now. Implement HOST_REBOOT
    // XXX Notify the driver subsystem of the shutdown here so that drivers get a chance
    // XXX to e.g. park the heads of a hard disk
    // XXX Turn the machine off or restart it here if the hardware is able to do this


    // The hardware can't be turned off by software (e.g. Amiga). Wait until the user
    // turns it off. Not even a termination of the calling process ends this wait.
    for (;;) {
        (void)vcpu_sigwait(&pp->clk_wait_queue, SIGSET_EMPTY, SIGWAIT_NOABORT, TICKS_MAX, NULL);
    }

    /* NOT REACHED */
    return EOK;
}
