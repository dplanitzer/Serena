// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef _KPI_PROCESS_H
#define _KPI_PROCESS_H 1

#include <_cmndef.h>
#include <stdint.h>
#include <kpi/kei.h>
#include <kpi/nanotime.h>
#include <kpi/types.h>

#define PROC_SELF    0


// proc_ctx_t aux array entry types. Ignore types that you don't recognize. The
// array is terminated with a AT_END entry.
#define AT_END      0
#define AT_EXEC_HDR 1   /* Pointer to the executable header */
#define AT_KEI      2   /* Pointer to the KEI function table */

typedef struct proc_aux_entry {
    int     type;
    union {
        ssize_t i;
        void*   p;
    }       u;
} proc_aux_entry_t;

// The process context contains the argument and environment vectors of the
// process. It is set up at exec time and it is stored in the address space of
// the process. A pointer to this data structure is passed to the first function
// that is executed on the main vcpu. This function should store the pointer in
// a global variable to enable easy access to the reference data.
typedef struct proc_ctx {
    size_t                      argc;           // Number of command line arguments passed to the process. Argv[0] holds the path to the process through which it was started
    char* _Nullable * _Nonnull  argv;           // Pointer to the base of the command line arguments table. Last entry is NULL

    size_t                      envc;
    char* _Nullable * _Nonnull  envv;           // Pointer to the base of the environment table. Last entry holds NULL.

    proc_aux_entry_t* _Nonnull  aux;            // Pointer to an array of proc_aux_entry_t entries
} proc_ctx_t;


// Scheduling parameters that apply to a process as a whole
#define SCHED_QUANTUM_BOOST 1       /* param range: 0..15 */
#define SCHED_NICE          2       /* param range: 0..63 */


// Process run state
#define PROC_STATE_RUNNING      0       /* This means that either at least one vcpu is in running state or that all vcpus are waiting for something and the process is not suspended */
#define PROC_STATE_SUSPENDED    1       /* Process is suspended */
#define PROC_STATE_TERMINATED   2       /* Process has terminated and parent processes hasn't reaped it yet */

// Process flags


// Information about a process
typedef void* proc_info_ref;

#define PROC_INFO_BASIC 1
#define PROC_INFO_TIMES 2
#define PROC_INFO_IDS   3
#define PROC_INFO_USER  4


typedef struct proc_basic_info {
    pid_t           pid;
    pid_t           ppid;
    pid_t           pgrp;
    pid_t           sid;

    uid_t           uid;
    gid_t           gid;
    fs_perms_t      umask;

    int             run_state;
    unsigned int    flags;

    uint64_t        vm_size;                // size of process address space in bytes

    size_t          cmdline_size;           // size of the process command line string list including the terminating '\0'
    size_t          env_size;               // size of the process environment string list including the terminating '\0'

    size_t          vcpu_count;             // number of vcpus bound to process right now
    size_t          vcpu_lifetime_count;    // number of vcpus that have been bound to the process over its whole lifetime. Includes no longer acquired vcpus
    size_t          vcpu_waiting_count;     // number of vcpus that are currently bound to the process and in waiting or suspended state
} proc_basic_info_t;


typedef struct proc_times_info {
    nanotime_t  creation_time;      // Time when the process was created

    nanotime_t  user_time;          // Time the process has spent running in user mode since creation. This includes currently acquired and formerly acquired vcpus
    nanotime_t  system_time;        // Time the process has spent running in system/kernel mode since creation. This includes currently acquired and formerly acquired vcpus
    nanotime_t  wait_time;          // Time the process has spent in waiting or suspended state since creation. This includes currently acquired and formerly acquired vcpus

    nanotime_t  acq_user_time;      // Time the process has spent running in user mode since creation. Acquired vcpus only
    nanotime_t  acq_system_time;    // Time the process has spent running in system/kernel mode since creation. Acquired vcpus only
    nanotime_t  acq_wait_time;      // Time the process has spent in waiting or suspended state since creation. Acquired vcpus only
} proc_times_info_t;


typedef struct proc_ids_info {
    pid_t           pid;
    pid_t           ppid;
    pid_t           pgrp;
    pid_t           sid;
} proc_ids_info_t;


typedef struct proc_user_info {
    uid_t           uid;
    gid_t           gid;
} proc_user_info_t;


// Process properties
#define PROC_PROP_CWD       1       /* current working directory of the process */
#define PROC_PROP_NAME      2       /* filename of the executable file, including its extension */
#define PROC_PROP_ABSPATH   3       /* absolute path of the executable file at the time it was executed. May contain "." and "..". See realpath_r(). The interpreter if a script was executed. Empty if not known */
#define PROC_PROP_CMDLINE   4       /* argv style, NUL separated command line arguments */
#define PROC_PROP_ENVIRON   5       /* argv style, NUL separated environment variable definitions */


// Well-known PIDs. These PIDs are guaranteed to remain stable and locked in
// from OS release to OS release
#define PID_SELF    0
#define PID_KERNELD 1
#define PID_SYSTEMD 2

#endif /* _KPI_PROCESS_H */
