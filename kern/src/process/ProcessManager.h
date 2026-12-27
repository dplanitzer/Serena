// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef ProcessManager_h
#define ProcessManager_h

#include "Process.h"
#include <kpi/host.h>


// The process manager manages the set of processes that are alive and globally
// visible. Globally visible here means that it is possible to look up the
// processes by PID.
extern ProcessManagerRef _Nonnull  gProcessManager;


// Creates the process manager.
extern errno_t ProcessManager_Create(ProcessManagerRef _Nullable * _Nonnull pOutSelf);


// Registers the given process and assigns it a unique pid.
// A process will only become visible to other processes after it has been
// registered. Returns ESRCH if 'pp' is a group member and the group or the
// session with the provided group/session id doesn't exist (has no registered
// member). Returns EPERM if the group belongs to a different session.
extern errno_t ProcessManager_Register(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp);


// Looks up the process for the given PID. Returns NULL if no such process is
// registered with the process manager and otherwise returns a strong reference
// to the process object. The caller is responsible for releasing the reference
// once no longer needed.
extern ProcessRef _Nullable ProcessManager_CopyProcessForPid(ProcessManagerRef _Nonnull self, int pid);

// Returns the number of processes currently registered.
extern size_t ProcessManager_GetProcessCount(ProcessManagerRef _Nonnull self);

extern errno_t ProcessManager_GetProcessIds(ProcessManagerRef _Nonnull self, pid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore);

// Waits until a child process of 'pp' enters the state 'wstate' and returns the
// new state in 'res'. 'match' and 'id' select the child processes. Only takes
// observed children into account. Reaps the child if it has terminated. Returns
// ECHILD if there is no matching child, EAGAIN if 'flags' has WAIT_NONBLOCKING
// set and no child is in the requested state and EABORTED if the calling vcpu is
// aborted while it waits.
extern errno_t ProcessManager_WaitForChildState(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp, int wstate, int match, pid_t id, int flags, proc_waitres_t* _Nonnull res);

// Wakes up the vcpus of the parent of 'pp' that are waiting for a state change if
// the parent observes 'pp'. Returns true if this is the case and false otherwise.
// The caller must not hold the lock of 'pp'.
extern bool ProcessManager_WakeupParent(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp);


// Registers the child process of 'pp' that is named by 'chg' with the event monitor
// 'monitor'. The monitor must belong to 'pp'. The registration goes away when the
// child is reaped. Returns ECHILD if there is no such child or if it isn't observed.
extern errno_t ProcessManager_MonitorChild(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp, struct EventMonitor* _Nonnull monitor, const struct evm_change* _Nonnull chg);


// Terminates all child processes of 'pp' and waits until all of them are gone.
// The calling vcpu must be the last vcpu in 'pp' so that no new child processes
// can appear.
extern void ProcessManager_TerminateChildren(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp);

// Detaches the last vcpu 'vp' from the process 'pp' and enters the terminated
// state. The process turns into a zombie if its parent observes it. Otherwise it
// is reaped right away. Returns true if the parent observes the process and false
// otherwise. The caller must not touch 'pp' anymore after this function returns.
extern bool ProcessManager_PublishTermination(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp, vcpu_t _Nonnull vp, int reason, int arg);


// Finds the process that owns the memory that 'addr' points to. Returns true and
// information about the memory if there is such a process; false otherwise. Does
// not take any locks. Only meant to be used by the fatal error path. The result
// is best-effort.
extern bool ProcessManager_GetMemoryInfoUnlocked(ProcessManagerRef _Nonnull self, const void* _Nullable addr, proc_mem_info_t* _Nonnull info);


// Returns EOK if the process group 'pgrp' exists and belongs to the session
// 'sid'. Returns ESRCH if the group doesn't exist and EPERM if it belongs to a
// different session.
extern errno_t ProcessManager_ValidateProcessGroup(ProcessManagerRef _Nonnull self, pid_t pgrp, pid_t sid);


// Send the signal 'signo' to one or multiple process(es).
extern errno_t ProcessManager_SendSignal(ProcessManagerRef _Nonnull self, const sig_dispatch_t* _Nonnull dp);

// Sends the process event 'event' to one or multiple processes on behalf of the user
// 'uid'. 'target' is one of the PROC_TARGET_XXX values except for PROC_TARGET_PARENT.
// The kernel sends events as UID_ROOT. Must not be called while holding a lock that is
// needed to look at or stop a process.
extern errno_t ProcessManager_SendEvent(ProcessManagerRef _Nonnull self, uid_t uid, int target, pid_t id, int event);

#endif /* ProcessManager_h */
