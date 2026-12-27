// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef Process_h
#define Process_h

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <kern/signal.h>
#include <kobj/Any.h>
#include <kpi/exception.h>
#include <kpi/process.h>
#include <kpi/proc_wait.h>
#include <kpi/proc_spawn.h>
#include <kpi/types.h>
#include <kpi/vcpu.h>
#include <sched/vcpu.h>
#include <security/perm_check.h>

struct EventMonitor;
struct evm_change;


#define Process_GetCurrent() \
g_sched->running->proc

#define Process_GetCurrentId() \
Process_GetId(g_sched->running->proc)


extern ProcessRef _Nonnull Process_Retain(ProcessRef _Nonnull self);
extern void Process_Release(ProcessRef _Nullable self);


extern pid_t Process_GetId(ProcessRef _Nonnull self);
extern pid_t Process_GetParentId(ProcessRef _Nonnull self);
extern pid_t Process_GetSessionId(ProcessRef _Nonnull self);
extern uid_t Process_GetUserId(ProcessRef _Nonnull self);
extern gid_t Process_GetGroupId(ProcessRef _Nonnull self);


// Filesystem state
//
// The process owns its file hierarchy, root directory, current working
// directory, user and group id and umask. Filesystem operations never work on
// this state directly. They capture a snapshot of it first: the capture holds
// the process' filesystem lock only for as long as it takes to take references
// to the state. The filesystem operation then runs on the snapshot without
// holding any process lock and thus independently of other system calls and
// of anyone who wants to look at the process or send it a signal.

// Initializes the uninitialized filesystem operation 'fsop' with a snapshot of
// the filesystem state of the process. The caller must call FSOperation_Deinit()
// on 'fsop' once done with it.
//
// 'wd' selects the working directory of the filesystem operation: the current
// working directory of the process if it is FD_CWD and the directory that is
// open on the descriptor 'wd' otherwise. The working directory of the process
// itself does not change.
//
// Leaves 'fsop' uninitialized and returns an error if:
//   EBADF     'wd' is neither FD_CWD nor an open descriptor
//   ENOTDIR   'wd' is an open descriptor but not a directory
//   ESRCH     the process has already released its filesystem state because it
//             is a zombie
extern errno_t Process_CaptureFSOperationState(ProcessRef _Nonnull self, int wd, FSOperationRef _Nonnull fsop);

// Same as above, but the working directory of the filesystem operation is the
// directory 'wdir'. The current working directory of the process is used if
// 'wdir' is NULL. Use this function together with Process_AcquireWorkingDirectory()
// if the descriptor belongs to another process than the one that does the
// filesystem operation.
extern errno_t Process_CaptureFSOperationStateWithDirectory(ProcessRef _Nonnull self, InodeRef _Nullable wdir, FSOperationRef _Nonnull fsop);

// Returns the directory that is open on the descriptor 'wd' of the process with
// an acquired reference. Returns EOK and NULL if 'wd' is FD_CWD, EBADF if it is
// not an open descriptor and ENOTDIR if it is not a directory. The caller must
// relinquish the returned directory once done with it.
extern errno_t Process_AcquireWorkingDirectory(ProcessRef _Nonnull self, int wd, InodeRef _Nullable * _Nonnull pOutDir);

// Sets the current working directory of the process to the directory at 'path'.
// The caller must have search permission for the directory.
extern errno_t Process_SetWorkingDirectoryPath(ProcessRef _Nonnull self, const char* _Nonnull path);

// Sets the root directory of the process to the directory at 'path'. The
// working directory is moved to the new root directory if it is not inside of
// it. Meant to be used on a process that has not been started yet.
extern errno_t Process_SetRootDirectoryPath(ProcessRef _Nonnull self, const char* _Nonnull path);

// Sets the file creation mask of the process.
extern void Process_SetUMask(ProcessRef _Nonnull self, fs_perms_t umask);

// Changes the user and group identity of the process. Requires the permission to
// change the identity of a process. Descriptors that are already open stay usable.
extern errno_t Process_SetOwner(ProcessRef _Nonnull self, uid_t uid, gid_t gid);


// Terminates the calling process and stores 'reason' and 'arg' as the exit
// reason and associated argument (i.e. exit code) respectively. Note that this
// function never returns. It turns the calling process into a zombie and
// notifies the parent process so that it will eventually reap the zombie and
// free the it for good.
// @Entry Condition: calling vcpu must belong to the process 'self'
_Noreturn extern void Process_Terminate(ProcessRef _Nonnull self, int reason, int arg);

// Triggers the termination of any process. Returns before the process has terminated.
extern void Process_TriggerTermination(ProcessRef _Nonnull self, int reason, int arg);

// Suspend/resume all vcpus of the process. Do nothing if the process is terminating.
extern void Process_Stop(ProcessRef _Nonnull self, int reason, int arg, bool notify_parent);
extern void Process_Continue(ProcessRef _Nonnull self, int reason, int arg, bool notify_parent);


enum {
    kProcessControl_Terminate,
    kProcessControl_Suspend,
    kProcessControl_Resume
};

// Terminates, suspends or resumes the process. The process can't intercept this. The
// caller is responsible for the permission check.
extern void Process_Control(ProcessRef _Nonnull self, int op);

// Delivers the process event 'event' to all monitors that have registered it.
// Executes the default action if there are none. The caller is responsible for the
// permission check.
extern void Process_ReceiveEvent(ProcessRef _Nonnull self, int event);

// Registers a process event with the event monitor 'monitor'. The monitor must belong
// to this process.
extern errno_t Process_MonitorEvent(ProcessRef _Nonnull self, struct EventMonitor* _Nonnull monitor, const struct evm_change* _Nonnull chg);


// Checks whether the current process state matches the provide criteria 'mstate'
// If so then the state and the reason for transitioning to this state is returned
// and we note the fact that the status has been consumed. Otherwise EAGAIN is
// returned.
extern errno_t Process_GetMatchingState(ProcessRef _Nonnull self, int mstate, proc_waitres_t* _Nonnull res);

// Loads the executable at 'execPath' and prepares it for execution. The existing
// vcpus are relinquished, signal routes are freed and all open descriptors are
// closed if this is a replacement exec. The current (calling) vcpu becomes the
// new main vcpu in this case. If on the other hand this is the first exec() call
// on a new process then this function acquires a new main vcpu.
// A relative 'execPath' starts at the directory 'wdir' or at the current working
// directory of the process if 'wdir' is NULL. The current working directory of
// the process does not change.
extern errno_t Process_Exec(ProcessRef _Nonnull self, InodeRef _Nullable wdir, const char* _Nonnull execPath, const char* _Nullable argv[], const char* _Nullable env[]);

// Acquires a new vcpu for the process. Returns the vcpu in 'pOutVp' and its id
// in 'pOutId' (optional). The vcpu is resumed if 'attr' has _VCPU_RESUMED set.
// Note that a resumed vcpu may run and relinquish itself before this function
// returns. So 'pOutVp' must not be used to look at the vcpu in this case.
extern errno_t Process_AcquireVirtualProcessor(ProcessRef _Nonnull self, vcpu_func_t _Nonnull func, void* _Nullable arg, const vcpu_attr_t* _Nonnull attr, intptr_t udata, vcpu_t _Nullable * _Nonnull pOutVp, vcpuid_t* _Nullable pOutId);
_Noreturn extern void Process_RelinquishCurrentVirtualProcessor(ProcessRef _Nonnull self);


extern errno_t Process_SetExceptionHandler(ProcessRef _Nonnull self, const excpt_handler_t* _Nullable handler, excpt_handler_t* _Nullable old_handler);
extern void Process_GetExceptionHandler(ProcessRef _Nonnull self, excpt_handler_t* _Nonnull handler);


// Sends a signal to 'self' or another process. Allows you to target the vcpu or
// vcpu group 'vid' if 'target' is one of the vcpu targets and 'self' has the
// necessary privileges to target a vcpu in another process.
extern errno_t Process_SendSignal(ProcessRef _Nonnull self, int target, pid_t id, vcpuid_t vid, int signo);

// Receives the signal 'signo' at the process 'self'. Returns EOK on success and
// EPERM if the sender 'sndr' does not have the permission to send 'signo' to
// the process 'self'.
extern errno_t Process_ReceiveSignal(ProcessRef _Nonnull self, const sig_sndr_t* _Nonnull sndr, int target, vcpuid_t vid, int signo);

// Same as Process_ReceiveSignal(), except that it assumes that 'signo' is sent
// internally from the process 'self' to the process 'self'. So it does not do
// any permission checking.
extern errno_t Process_ReceiveInternalSignal(ProcessRef _Nonnull self, int target, vcpuid_t vid, int signo);

// Adds or deletes a route for the signal 'signo'.
extern errno_t Process_Sigroute(ProcessRef _Nonnull self, int op, int signo, int target, id_t id);


// Sets/gets a scheduling parameter
extern errno_t Process_GetSchedParam(ProcessRef _Nonnull self, int type, int* _Nonnull param);
extern errno_t Process_SetSchedParam(ProcessRef _Nonnull self, int type, const int* _Nonnull param);


// Returns a copy of a specific process property.
extern errno_t Process_GetProperty(ProcessRef _Nonnull self, int flavor, char* _Nonnull buf, size_t bufSize);

// Returns a copy of the process name without taking the process lock. Only meant
// to be used by the fatal error path where the lock may be held by the vcpu that
// crashed. The result is best-effort.
extern errno_t Process_GetNameUnlocked(ProcessRef _Nonnull self, char* _Nonnull buf, size_t bufSize);

// The kind of process memory that an address belongs to
#define PROC_MEM_PROGRAM        0   /* text, data and BSS segments of the executable */
#define PROC_MEM_OTHER          1   /* heap, process context or any other memory block */
#define PROC_MEM_USER_STACK     2
#define PROC_MEM_KERNEL_STACK   3

typedef struct proc_mem_info {
    pid_t                   pid;
    const char* _Nonnull    name;       // short process name
    int                     kind;
    size_t                  offset;     // PROC_MEM_PROGRAM: offset to the start of the text segment. Other: offset to the start of the memory block or stack
    char* _Nullable         base;       // Start of the text segment, memory block or stack
    vcpuid_t                vcpuid;     // vcpu owning the stack; 0 if not a stack
} proc_mem_info_t;

// Returns true and information about the memory that 'addr' points to if this
// memory belongs to the process; false otherwise. Does not take any locks. Only
// meant to be used by the fatal error path. The result is best-effort.
extern bool Process_GetMemoryInfoUnlocked(ProcessRef _Nonnull self, const void* _Nullable addr, proc_mem_info_t* _Nonnull info);

// Returns a copy of the receiver's information.
extern errno_t Process_GetInfo(ProcessRef _Nonnull self, int flavor, proc_info_ref _Nonnull info);

// Returns an array of vcpuid_t's corresponding to the currently acquired vcpus.
extern errno_t Process_GetVirtualProcessorIds(ProcessRef _Nonnull self, vcpuid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore);

// Returns the path to the driver entry in the /dev directory as seen by this
// process.
extern errno_t Process_GetPathForDriver(ProcessRef _Nonnull self, IODriverRef _Nonnull driver, char* _Nonnull buf, size_t bufSize);

#endif /* Process_h */
