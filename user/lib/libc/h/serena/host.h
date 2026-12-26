// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_HOST_H
#define _SERENA_HOST_H 1

#include <kpi/host.h>

__CPP_BEGIN

// Fills the buffer with an array of pid_t's of all currently existing processes.
// 'bufSize' is the size of the buffer in terms of the number of pid_t objects
// that it can hold. 'buf' will be terminated by a 0 pid_t. Thus 'bufSize' is
// expected to be equal to the number of pid_t's that should be returned plus 1.
// Returns 0 on success and if the buffer is big enough to hold the ids of
// all existing processes. Returns 1 if the buffer isn't big enough to hold the
// ids of all processes. However the buffer is still filled with as many ids as
// do fit. Returns -1 on an error.
//
// Note that the list of returned processes includes processes in all possible
// states, including the zombie state.
extern int host_processes(pid_t* _Nonnull buf, size_t bufSize);

// Fills the buffer with an array of fsid_t's of all currently mounted
// filesystems. 'bufSize' is the size of the buffer in terms of the number of
// fsid_t objects that it can hold. 'buf' will be terminated by a 0 fsid_t. Thus
// 'bufSize' is expected to be equal to the number of fsid_t's that should be
// returned plus 1.
// Returns 0 on success and if the buffer is big enough to hold the ids of
// all mounted filesystems. Returns 1 if the buffer isn't big enough to hold the
// ids of all filesystems. However the buffer is still filled with as many ids
// as do fit. Returns -1 on an error.
extern int host_filesystems(fsid_t* _Nonnull buf, size_t bufSize);

// Fills the buffer with an array of cpuid_t's of all detected and active logical
// CPUs. 'bufSize' is the size of the buffer in terms of the number of
// cpuid_t objects that it can hold. 'buf' will be terminated by a 0 cpuid_t.
// Thus 'bufSize' is expected to be equal to the number of cpuid_t's that should
// be returned plus 1.
// Returns 0 on success and if the buffer is big enough to hold the ids of
// all logical CPUs. Returns 1 if the buffer isn't big enough to hold the
// ids of all logical CPUs. However the buffer is still filled with as many ids
// as do fit. Returns -1 on an error.
extern int host_cpus(cpuid_t* _Nonnull buf, size_t bufSize);


// Returns information about the local host. 'flavor' selects the kinds of
// information that should be returned.
extern int host_info(int flavor, host_info_ref _Nonnull info);


// Returns information about the CPU with logical CPU id 'cpuid'. 'flavor'
// selects the kinds of information that should be returned.
extern int cpu_info(cpuid_t cpuid, int flavor, cpu_info_ref _Nonnull info);


// Shuts the machine down. This is the very last step of a system shutdown: it does not
// notify any processes and it does not write cached data to disk. Call fs_sync() first.
// Waits forever if the machine can not be turned off by software. Pass HOST_REBOOT in
// 'flags' to restart the machine instead. Note that HOST_REBOOT is not implemented yet
// and that it is ignored.
//
// Only the system systemd may do this. Fails with EPERM for every other process. This is
// the only error: the function never returns once the shutdown has started.
extern int host_shutdown(int flags);

__CPP_END

#endif /* _SERENA_HOST_H */
