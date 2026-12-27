// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef ProcessPriv_h
#define ProcessPriv_h

#include "Process.h"
#include <evm/EventSource.h>
#include <ext/rc.h>
#include <filemanager/FSOperation.h>
#include <handler/HandlerTable.h>
#include <kpi/signal.h>
#include <sched/cnd.h>
#include <sched/mtx.h>
#include <sched/waitqueue.h>
#include <vm/AddressSpace.h>


// Default stack size for user space vcpus
#define PROC_DEFAULT_USER_STACK_SIZE    CPU_PAGE_SIZE

// Size of the short process name buffer, including the trailing NUL
#define PROC_SHORT_NAME_SIZE    16


// Signal routes
struct sigroute {
    deque_node_t    qe;
    id_t            target_id;
    int16_t         use_count;
    int8_t          signo;
    int8_t          target;
};
typedef struct sigroute* sigroute_t;


// The reason for a state change
typedef struct state_change_reason {
    int      reason;    // reason for state change; 0 if no reason has been recorded yet or proc_wait() has already consumed it
    union {
        int exit_code;  // child process exit code
        int signo;      // signal that caused the process to terminate
        int excptno;    // exception that caused the process to terminate
        int event;      // process event that caused the state change
    }           u;
} state_change_reason_t;

#define _WAIT_REASON_NONE  0


// Process relationship information (owned & protected by ProcessManager)
typedef struct proc_rel {
    queue_node_t            pid_qe;     // pid_table chain entry.
    queue_t/*<Process>*/    children;
    queue_node_t            child_qe;
    cnd_t                   child_cnd;      // Signaled when a child changes its state or goes away. Used with the process manager lock
    EventSource             state_source;   // Observed by the monitors of my parent that want to know about my state changes. Registrations are added and I'm reaped while holding the process manager lock
    bool                    is_observed;    // The parent wants to wait for my state changes. I turn into a zombie when I terminate, until the parent has picked up my state. Otherwise I'm reaped right away
    bool                    is_abandoned;   // The parent is terminating and has told me to terminate too
} proc_rel_t;


// Process flags
#define PROC_FLAG_TERMINATING   0x01    /* Process_Terminate() has been called */
#define PROC_FLAG_USER          0x02    /* This is a user process. A process without this flag is owned by the kernel (e.g. special privileges apply; vcpus do not acquire a user stack) */
#define PROC_FLAG_EXECING       0x04    /* A vcpu is replacing the process image (Process_Exec()). Other execs and vcpu acquisitions fail meanwhile */


typedef struct Process {
    proc_rel_t                      rel;        // process relationships maintained by the process manager. Must be the first field here

    ref_count_t                     retainCount;
    mtx_t                           mtx;

    pid_t                           pid;        // my PID
    pid_t                           ppid;       // parent's PID
    pid_t                           pgrp;       // Group id. I'm the group leader if pgrp == pid
    pid_t                           sid;        // (Login) session id. I'm the session leader if sid == pid 

    // Process state management
    vcpu_t _Nullable                terminator_vcpu;    // vcpu coordinating process termination
    int8_t                          run_state;
    state_change_reason_t           run_state_reason;   // reason why we entered the current run state
    int8_t                          termination_reason; // why 'terminator_vcpu' was told to terminate the process
    int                             termination_arg;
    uint8_t                         flags;

    // Process image
    AddressSpace                    addr_space;
    char* _Nullable                 txt_base;       // Address of the text segment of the executable. The data and BSS segments follow it in the same memory block. NULL until the first exec()
    proc_ctx_t* _Nullable           ctx_base;       // Base address to the contiguous memory region holding the proc_ctx_t structure, command line arguments and environment. NULL until the first exec()
    size_t                          arg_size;       // Size of arg_strings in terms of bytes. Includes the trailing '\0'
    char* _Nullable                 arg_strings;    // Consecutive list of NUL-terminated process argument strings. End is marked by an empty string  
    size_t                          env_size;       // Size of env_strings in terms of bytes. Includes the trailing '\0'
    char* _Nullable                 env_strings;    // Consecutive list of NUL-terminated process environment strings. End is marked by an empty string
    char                            short_name[PROC_SHORT_NAME_SIZE];   // Filename component of the process path, truncated to PROC_SHORT_NAME_SIZE-1 characters. Survives zombification

    excpt_handler_t                 excpt_handler;  // atomic: exception handler and argument

    // VPs
    deque_t                         vcpu_queue;     // deque_t of VPs [mtx]
    size_t                          vcpu_count;
    size_t                          vcpu_lifetime_count;
    size_t                          vcpu_waiting_count;
    vcpuid_t                        next_avail_vcpuid;

    // Scheduling parameters
    int8_t                          quantum_boost;
    int8_t                          sched_nice;
    int8_t                          reserved[2];

    // Handlers
    HandlerTable                  HandlerTable;     // I/O channels (aka sharable resources)
    
    // Filesystem state. Protected by 'fs_mtx' which is a leaf lock: nothing but
    // reference counting is done while holding it. Never do filesystem
    // operations directly on this state. Capture a snapshot of it with
    // Process_CaptureFSOperationState() instead and use the snapshot.
    mtx_t                           fs_mtx;
    FileHierarchyRef _Nullable      fs_hierarchy;   // NULL once the process has released its filesystem state (zombie)
    InodeRef _Nullable              fs_root_dir;
    InodeRef _Nullable              fs_cwd;
    fs_perms_t                      fs_umask;       // Mask of file permissions that are filtered out from user supplied permissions when creating a filesystem object
    uid_t                           ruid;           // Real user identity inherited from the parent process / set at spawn time or by Process_SetOwner()
    gid_t                           rgid;

    // Times stats
    nanotime_t                      creation_time;
    ticks_t                         usr_ticks;         // number of clock ticks this process has spent running in user space across all vcpus (former + current)
    ticks_t                         sys_ticks;       // number of clock ticks this process has spent running in system space across all vcpus (former + current)
    ticks_t                         wait_ticks;         // number of clock ticks this process has spent waiting or suspended across all vcpus (former + current)
    ticks_t                         rq_usr_ticks;      // number of clock ticks this process has spent running in user space across all relinquished vcpus
    ticks_t                         rq_sys_ticks;    // number of clock ticks this process has spent running in system space across all relinquished vcpus
    ticks_t                         rq_wait_ticks;      // number of clock ticks this process has spent waiting or suspended across all relinquished vcpus

    // All VPs that belong to this process and are currently in a clock_sleep()
    struct waitqueue                clk_wait_queue;
    
    // All VPs blocking on a sig_wait()
    struct waitqueue                siwa_queue;
    
    // Signal routes
    deque_t/*<struct sigroute>*/    sig_routes;

    // Process events. Observed by my own monitors
    EventSource                     evt_source;
} Process;


// Sets the short process name from argv[0] of the current process context.
extern void _proc_set_short_name(ProcessRef _Nonnull _Locked self);

extern void Process_Init(ProcessRef _Nonnull self, ProcessRef _Locked _Nullable parent, bool isUser, FileHierarchyRef _Nonnull fh, InodeRef _Nonnull pRootDir, InodeRef _Nonnull pWorkingDir, uid_t uid, gid_t gid, fs_perms_t umask);

// Releases the file hierarchy, root and working directory of the process. Safe
// to call more than once. Captures fail with ESRCH afterwards.
extern void _proc_release_fs_state(ProcessRef _Nonnull self);

// Creates a new child user process and publishes it to the process manager.
// This function returns a strong reference to the new process. The caller should
// release this strong reference when no longer needed. Note that the process
// manager maintains a strong reference to all living processes. This reference
// keeps them alive.
extern errno_t Process_CreateUserChild(ProcessRef _Nonnull self, const proc_spawnattr_t* _Nonnull attr, FileHierarchyRef _Nullable ovrFh, ProcessRef _Nullable * _Nonnull pOutChild);

// Returns the vcpus of a process that has never been started (not registered
// and still in the initial stopped state) to the vcpu pool. Used to clean up if
// the registration of a new process fails after its first exec.
extern void Process_DiscardUnstartedVirtualProcessors(ProcessRef _Nonnull self);

// Applies the given list of spawn actions to the process.
extern errno_t Process_ApplyActions(ProcessRef _Nonnull self, const proc_spawn_actions_t* _Nonnull actions, ProcessRef _Nonnull parent, size_t* _Nonnull pOutFailedActionIndex);


_Noreturn extern void uproc_relinquish_vcpu_self(void);


extern bool _proc_is_terminating(ProcessRef _Nonnull _Locked self);

#define _proc_is_user(__self) \
(((__self)->flags & PROC_FLAG_USER) == PROC_FLAG_USER)

// Removes the vcpu 'vp' from the process and associates it with kerneld. The
// caller must not touch the process after it has dropped the process lock if
// 'vp' is the calling vcpu because the process may be reaped at any time after
// that. Does not free the user stack of the vcpu. The stack is freed together
// with the address space if the caller hasn't freed it before the detach.
extern void _proc_detach_vcpu(ProcessRef _Nonnull _Locked self, vcpu_t _Nonnull vp);

// Returns the calling vcpu to the vcpu pool. It must have been detached from
// its process before.
_Noreturn extern void _proc_relinquish_detached_vcpu(vcpu_t _Nonnull vp);

// Allocates a user stack from the address space 'as'. 'size' is rounded up to a
// multiple of the CPU page size and it is at least PROC_DEFAULT_USER_STACK_SIZE.
extern errno_t _proc_alloc_user_stack(AddressSpaceRef _Nonnull as, size_t size, stk_t* _Nonnull pOutStack);

// Acquires a new vcpu. 'ustk' is the user stack that the vcpu should use. It must
// be allocated from the address space that the process will use once the vcpu
// starts running. If 'ustk' is NULL then a stack is allocated from the current
// address space of the process if this is a user process.
extern errno_t _proc_acquire_vcpu(ProcessRef _Nonnull _Locked self, vcpu_func_t _Nonnull func, void* _Nullable arg, const vcpu_attr_t* _Nonnull attr, const stk_t* _Nullable ustk, intptr_t udata, vcpu_t _Nullable * _Nonnull pOutVp);

// Records the new run state and the reason for the state change.
extern void _proc_set_state(ProcessRef _Nonnull _Locked self, int state, int reason, intptr_t arg);

// Tells the parent process about a state change of 'self'. Does nothing if the
// parent doesn't observe 'self'. The caller must hold neither the process lock
// nor the process manager lock.
extern void _proc_notify_parent(ProcessRef _Nonnull self);

// Sends SIG_CHILD to the parent process 'ppid'. The caller must hold neither
// the process lock nor the process manager lock because the signal is delivered
// through the process manager and it locks the parent.
extern void _proc_send_sigchild(pid_t ppid);

// Stop/continue the process. Both functions temporarily drop 'mtx' if they
// notify the parent. A vcpu that stops its own process is suspended at the end
// of its current system call.
extern void _proc_stop(ProcessRef _Nonnull _Locked self, int reason, int arg, bool notify_parent);
extern void _proc_continue(ProcessRef _Nonnull _Locked self, int reason, int arg, bool notify_parent);

// Tells a vcpu of the process to terminate the process. Does nothing if this has
// already happened.
extern void _proc_trigger_termination(ProcessRef _Nonnull _Locked self, int reason, int arg);

// Checks whether the state of a child process has changed. See ProcessManager_MonitorChild()
extern const EventSourceMethods g_process_state_methods;

extern void _proc_abort_other_vcpus(ProcessRef _Nonnull _Locked self);
// Waits until the calling vcpu is the only vcpu left in the process. If
// 'abortable' is true then returns EABORTED as soon as the calling vcpu is
// aborted and EOK otherwise.
extern errno_t _proc_reap_vcpus(ProcessRef _Nonnull self, bool abortable);

extern void _proc_destroy_sigroutes(ProcessRef _Nonnull _Locked self);
extern void _proc_destroy_sigroutes_except_for_vcpuid(ProcessRef _Nonnull _Locked self, vcpuid_t vid);
extern void _proc_reassign_sigroutes_to_vcpuid(ProcessRef _Nonnull _Locked self, vcpuid_t oldid, vcpuid_t newid);

extern vcpu_t _Nullable _proc_vcpu_for_id(ProcessRef _Nonnull self, vcpuid_t id);

#endif /* ProcessPriv_h */
