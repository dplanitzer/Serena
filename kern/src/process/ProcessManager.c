// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessManager.h"
#include "ProcessPriv.h"
#include <assert.h>
#include <limits.h>
#include <evm/EventMonitor.h>
#include <ext/hash.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
#include <kpi/proc_event.h>
#include <sched/mtx.h>


#define proc_from_pid_qe(__ptr) \
(ProcessRef) (((uint8_t*)__ptr) - offsetof(proc_rel_t, pid_qe))

#define proc_from_child_qe(__ptr) \
(ProcessRef) (((uint8_t*)__ptr) - offsetof(proc_rel_t, child_qe))


#define HASH_CHAIN_COUNT    16
#define HASH_CHAIN_MASK     (HASH_CHAIN_COUNT - 1)


typedef struct ProcessManager {
    mtx_t                   mtx;
    pid_t                   next_pid;
    bool                    pids_wrapped;   // true once next_pid has wrapped around. Pids have to be checked for reuse from then on
    size_t                  proc_count;
    queue_t/*<Process>*/    pid_table[HASH_CHAIN_COUNT];     // pid_t -> Process
} ProcessManager;


ProcessManagerRef   gProcessManager;


errno_t ProcessManager_Create(ProcessManagerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    ProcessManagerRef self;
    
    try(kalloc_cleared(sizeof(ProcessManager), (void**) &self));
    
    mtx_init(&self->mtx);
    self->next_pid = 1;

catch:
    *pOutSelf = self;
    return err;
}

// Returns a weak reference to the process named by 'pid'. NULL if such a process
// does not exist.
static ProcessRef _Nullable _get_proc_by_pid(ProcessManagerRef _Nonnull _Locked self, pid_t pid)
{
    queue_for_each(&self->pid_table[hash_scalar(pid) & HASH_CHAIN_MASK], queue_node_t, it,
        ProcessRef cp = proc_from_pid_qe(it);

        if (cp->pid == pid) {
            return cp;
        }
    )

    return NULL;
}

// Checks whether the process group 'pgrp' exists and whether it belongs to the
// session 'sid'. A group exists as long as at least one of its members is
// registered. This is not necessarily the group leader because the leader may
// exit and be reaped before the other members (e.g. the first process of a
// pipeline). Returns ESRCH if the group doesn't exist and EPERM if it belongs
// to a different session.
static errno_t _validate_group(ProcessManagerRef _Nonnull _Locked self, pid_t pgrp, pid_t sid)
{
    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        queue_for_each(&self->pid_table[i], queue_node_t, it,
            ProcessRef cp = proc_from_pid_qe(it);

            if (cp->pgrp == pgrp) {
                // All members of a group belong to the same session
                return (cp->sid == sid) ? EOK : EPERM;
            }
        )
    }

    return ESRCH;
}

errno_t ProcessManager_ValidateProcessGroup(ProcessManagerRef _Nonnull self, pid_t pgrp, pid_t sid)
{
    mtx_lock(&self->mtx);
    const errno_t err = _validate_group(self, pgrp, sid);
    mtx_unlock(&self->mtx);

    return err;
}

// Returns true if at least one member of the session 'sid' is registered.
static bool _has_session_member(ProcessManagerRef _Nonnull _Locked self, pid_t sid)
{
    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        queue_for_each(&self->pid_table[i], queue_node_t, it,
            ProcessRef cp = proc_from_pid_qe(it);

            if (cp->sid == sid) {
                return true;
            }
        )
    }

    return false;
}

// Returns true if 'id' is in use as the pid, group id or session id of a
// registered process. A group or session id must not be reused as a pid while
// the group or session exists.
static bool _is_id_in_use(ProcessManagerRef _Nonnull _Locked self, pid_t id)
{
    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        queue_for_each(&self->pid_table[i], queue_node_t, it,
            ProcessRef cp = proc_from_pid_qe(it);

            if (cp->pid == id || cp->pgrp == id || cp->sid == id) {
                return true;
            }
        )
    }

    return false;
}

// Returns the next unused pid. Pids are handed out in increasing order. Once we
// reach the maximum pid we wrap around and reuse the pids of processes that no
// longer exist. Pids of kerneld and systemd are never reused.
static pid_t _get_next_pid(ProcessManagerRef _Nonnull _Locked self)
{
    for (;;) {
        const pid_t pid = self->next_pid;

        if (self->next_pid == INT_MAX) {
            self->next_pid = PID_SYSTEMD + 1;
            self->pids_wrapped = true;
        }
        else {
            self->next_pid++;
        }

        if (!self->pids_wrapped || !_is_id_in_use(self, pid)) {
            return pid;
        }
    }
}

static errno_t _register_process(ProcessManagerRef _Nonnull _Locked self, ProcessRef _Nonnull pp)
{
    decl_try_err();

    // Validate parameters:
    // pp->pid == 0
    // pp->ppid >= 1
    // pp->sid == 0 || session exists
    // pp->pgrp == 0 || group exists and belongs to session pp->sid
    assert(pp->pid == 0);

    if (pp->sid != 0) {
        if (!_has_session_member(self, pp->sid)) {
            return ESRCH;
        }
    }
    if (pp->pgrp != 0) {
        err = _validate_group(self, pp->pgrp, pp->sid);
        if (err != EOK) {
            return err;
        }
    }


    // Assign pid; pgrp and sid if needed
    pp->pid = _get_next_pid(self);
    if (pp->pgrp == 0) {
        pp->pgrp = pp->pid;
    }
    if (pp->sid == 0) {
        pp->sid = pp->pid;
    }
    

    // Add the new process to our relationship lists
    if (pp->pid != pp->ppid) {
        ProcessRef the_parent = _get_proc_by_pid(self, pp->ppid);
        assert(the_parent != NULL);

        queue_add_last(&the_parent->rel.children, &pp->rel.child_qe);
    }

    queue_add_first(&self->pid_table[hash_scalar(pp->pid) & HASH_CHAIN_MASK], &pp->rel.pid_qe);
    self->proc_count++;

    return EOK;
}

static void _deregister_process(ProcessManagerRef _Nonnull _Locked self, ProcessRef _Nonnull pp)
{
    if (pp->pid == 0) {
        return;
    }

    ProcessRef the_parent = _get_proc_by_pid(self, pp->ppid);
    assert(the_parent != NULL);

    // Nobody can add a registration because this needs our lock
    if (!EventSource_IsEmpty(&pp->rel.state_source)) {
        HandlerTable_RemoveRegistrations(&the_parent->HandlerTable, EVM_SRC_CHILD, pp->pid);
    }

    ProcessRef prev_child = NULL;
    queue_for_each(&the_parent->rel.children, queue_node_t, it,
        ProcessRef cp = proc_from_child_qe(it);

        if (cp->pid == pp->pid) {
            queue_remove(&the_parent->rel.children, (prev_child) ? &prev_child->rel.child_qe : NULL, &pp->rel.child_qe);
            break;
        }
        prev_child = cp;
    )

    
    ProcessRef prev_p = NULL;
    queue_t* pid_chain = &self->pid_table[hash_scalar(pp->pid) & HASH_CHAIN_MASK];
    queue_for_each(pid_chain, queue_node_t, it,
        ProcessRef cp = proc_from_pid_qe(it);

        if (cp->pid == pp->pid) {
            queue_remove(pid_chain, (prev_p) ? &prev_p->rel.pid_qe : NULL, &pp->rel.pid_qe);
            break;
        }
        prev_p = cp;
    )
    self->proc_count--;
}

errno_t ProcessManager_Register(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    err = _register_process(self, pp);
    if (err == EOK) {
        // Take a strong reference out on the new process
        Process_Retain(pp);
    }
    mtx_unlock(&self->mtx);

    return err;
}


ProcessRef _Nullable ProcessManager_CopyProcessForPid(ProcessManagerRef _Nonnull self, pid_t pid)
{
    mtx_lock(&self->mtx);

    ProcessRef the_p = _get_proc_by_pid(self, pid);
    if (the_p) {
        Process_Retain(the_p);
    }

    mtx_unlock(&self->mtx);

    return the_p;
}

size_t ProcessManager_GetProcessCount(ProcessManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t r = self->proc_count;
    mtx_unlock(&self->mtx);
    return r;
}


// Checks whether an observed child process of 'pp' matches the state 'wstate' and
// returns its state and the child if so. Returns ECHILD if there is no matching
// child process and EAGAIN if there is one but it isn't in the requested state.
static errno_t _get_matching_child_state(ProcessManagerRef _Nonnull _Locked self, ProcessRef _Nonnull pp, int wstate, int match, pid_t id, proc_waitres_t* _Nonnull res, ProcessRef _Nullable * _Nonnull pOutChild)
{
    bool hasChild = false;

    queue_for_each(&pp->rel.children, queue_node_t, it,
        ProcessRef cp = proc_from_child_qe(it);

        if (cp->rel.is_observed
            && (match == WAIT_ANY || (match == WAIT_PID && cp->pid == id) || (match == WAIT_GROUP && cp->pgrp == id))) {
            const errno_t err = Process_GetMatchingState(cp, wstate, res);

            if (err == EOK) {
                *pOutChild = cp;
            }
            if (err != EAGAIN) {
                return err;
            }
            hasChild = true;
        }
    )

    return (hasChild) ? EAGAIN : ECHILD;
}

errno_t ProcessManager_WaitForChildState(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp, int wstate, int match, pid_t id, int flags, proc_waitres_t* _Nonnull res)
{
    decl_try_err();
    ProcessRef cp = NULL;
    bool doRelease = false;

    switch (wstate) {
        case WAIT_FOR_ANY:
        case WAIT_FOR_RESUMED:
        case WAIT_FOR_SUSPENDED:
        case WAIT_FOR_TERMINATED:
            break;

        default:
            return EINVAL;
    }

    switch (match) {
        case WAIT_PID:
        case WAIT_GROUP:
        case WAIT_ANY:
            break;

        default:
            return EINVAL;
    }


    // A child changes its state first and then takes our lock to wake us up. We
    // hold the lock from the check until we are on the wait queue. So we either
    // see the new state or we receive the wakeup.
    mtx_lock(&self->mtx);
    for (;;) {
        err = _get_matching_child_state(self, pp, wstate, match, id, res, &cp);
        if (err != EAGAIN || (flags & WAIT_NONBLOCKING) == WAIT_NONBLOCKING) {
            break;
        }

        err = cnd_wait_abortable(&pp->rel.child_cnd, &self->mtx);
        if (err != EOK) {
            break;
        }
    }

    // Reap the process if it has reached terminated state. Note that a child only
    // enters this state while holding our lock
    if (err == EOK && cp->run_state == PROC_STATE_TERMINATED) {
        _deregister_process(self, cp);
        doRelease = true;
    }
    mtx_unlock(&self->mtx);

    if (doRelease) {
        // Drop our strong reference on the process after dropping our lock
        Process_Release(cp);
    }

    return err;
}

static void _wakeup_parent(ProcessManagerRef _Nonnull _Locked self, ProcessRef _Nonnull pp)
{
    ProcessRef the_parent = _get_proc_by_pid(self, pp->ppid);

    // There is no parent if 'pp' has already been reaped
    if (the_parent) {
        cnd_broadcast(&the_parent->rel.child_cnd);
        EventSource_Post(&pp->rel.state_source, 0);
    }
}

bool ProcessManager_WakeupParent(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp)
{
    mtx_lock(&self->mtx);
    const bool isObserved = pp->rel.is_observed;
    if (isObserved) {
        _wakeup_parent(self, pp);
    }
    mtx_unlock(&self->mtx);

    return isObserved;
}

errno_t ProcessManager_MonitorChild(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp, EventMonitorRef _Nonnull monitor, const evm_change_t* _Nonnull chg)
{
    errno_t err = ECHILD;

    mtx_lock(&self->mtx);
    queue_for_each(&pp->rel.children, queue_node_t, it,
        ProcessRef cp = proc_from_child_qe(it);

        if (cp->pid == chg->id) {
            if (cp->rel.is_observed) {
                err = EventMonitor_AddRegistration(monitor, chg, &cp->rel.state_source, &g_process_state_methods, cp);
            }
            break;
        }
    )
    mtx_unlock(&self->mtx);

    return err;
}

void ProcessManager_TerminateChildren(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp)
{
    mtx_lock(&self->mtx);

    // Tell every child to terminate. Nobody is going to pick up their state
    // anymore. So they have to reap themselves from now on and we reap those that
    // are already zombies. A signal can't be delivered while holding our lock.
    // That's why we do one child at a time.
    for (;;) {
        ProcessRef cp = NULL;

        queue_for_each(&pp->rel.children, queue_node_t, it,
            ProcessRef the_child = proc_from_child_qe(it);

            if (!the_child->rel.is_abandoned) {
                cp = the_child;
                break;
            }
        )
        if (cp == NULL) {
            break;
        }

        const bool isZombie = (cp->run_state == PROC_STATE_TERMINATED) ? true : false;
        cp->rel.is_abandoned = true;
        cp->rel.is_observed = false;

        if (isZombie) {
            // We take over the reference of the process manager
            _deregister_process(self, cp);
        }
        else {
            Process_Retain(cp);
        }
        mtx_unlock(&self->mtx);

        if (!isZombie) {
            // This is not subject to permission checks. The child may run as a
            // different user than we do
            Process_Control(cp, kProcessControl_Terminate);
        }
        Process_Release(cp);

        mtx_lock(&self->mtx);
    }


    // Every child wakes us up after it has reaped itself. This wait must not be
    // aborted because we are already terminating
    while (!queue_empty(&pp->rel.children)) {
        (void)cnd_wait(&pp->rel.child_cnd, &self->mtx);
    }

    mtx_unlock(&self->mtx);
}

bool ProcessManager_PublishTermination(ProcessManagerRef _Nonnull self, ProcessRef _Nonnull pp, vcpu_t _Nonnull vp, int reason, int arg)
{
    // Our lock covers the state change, the decision who reaps the process and the
    // wakeup. The parent could otherwise reap and free the process or stop
    // observing it while we're still working on it.
    mtx_lock(&self->mtx);

    mtx_lock(&pp->mtx);
    _proc_detach_vcpu(pp, vp);
    pp->terminator_vcpu = NULL;
    _proc_set_state(pp, PROC_STATE_TERMINATED, reason, arg);
    mtx_unlock(&pp->mtx);

    const bool isObserved = pp->rel.is_observed;
    _wakeup_parent(self, pp);
    if (!isObserved) {
        _deregister_process(self, pp);
    }

    mtx_unlock(&self->mtx);

    if (!isObserved) {
        // Drop the strong reference of the process manager
        Process_Release(pp);
    }

    return isObserved;
}


errno_t ProcessManager_GetProcessIds(ProcessManagerRef _Nonnull self, pid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
{
    decl_try_err();
    size_t idx = 0;

    // Min is 2 because there must be one process that is executing this code + the trailing 0
    if (bufSize < 2) {
        return ERANGE;
    }

    mtx_lock(&self->mtx);
    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        queue_for_each(&self->pid_table[i], queue_node_t, it,
            ProcessRef p = proc_from_pid_qe(it);

            buf[idx++] = Process_GetId(p);
            if (idx == bufSize-1) {
                i = HASH_CHAIN_COUNT;
                break;
            }
        )
    }

    buf[idx] = 0;
    *out_hasMore = (self->proc_count > idx) ? 1 : 0;
    mtx_unlock(&self->mtx);

    return err;
}

// Upper bound for the number of processes per hash chain that we look at. The
// chain may be damaged if the kernel has crashed and we don't want to loop
// forever in this case.
#define MAX_CHAIN_PROCS_TO_SEARCH   64

bool ProcessManager_GetMemoryInfoUnlocked(ProcessManagerRef _Nonnull self, const void* _Nullable addr, proc_mem_info_t* _Nonnull info)
{
    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        const queue_node_t* np = self->pid_table[i].first;

        for (int n = 0; np && n < MAX_CHAIN_PROCS_TO_SEARCH; n++) {
            if (Process_GetMemoryInfoUnlocked(proc_from_pid_qe(np), addr, info)) {
                return true;
            }

            np = np->next;
        }
    }

    return false;
}

// Signals are delivered without holding the process manager lock: delivering a
// signal locks the receiving process and it may stop the process, which notifies
// its parent through the process manager, and it may suspend the sending vcpu if
// it belongs to the receiving process. We take strong references to the
// receivers while holding the lock and we deliver after dropping the lock.

// Number of receivers a process collection signal can be delivered to without
// allocating memory
#define SIG_COLLECTION_INLINE_COUNT 16


static errno_t _send_signal_to_proc(ProcessManagerRef _Nonnull self, const sig_dispatch_t* _Nonnull dp)
{
    ProcessRef target_p = ProcessManager_CopyProcessForPid(self, dp->rcvr.id);

    if (target_p == NULL) {
        return ESRCH;
    }

    const errno_t err = Process_ReceiveSignal(target_p, &dp->sndr, dp->rcvr.target, dp->rcvr.vid, dp->signo);
    Process_Release(target_p);

    return err;
}

// Returns true if 'cp' is a member of the process collection 'target', 'id'.
static bool _is_collection_member(ProcessRef _Nonnull cp, int target, pid_t id)
{
    switch (target) {
        case PROC_TARGET_CHILDREN:
            // kerneld is its own parent but not its own child
            return (cp->ppid == id && cp->pid != id) ? true : false;

        case PROC_TARGET_GROUP:
            return (cp->pgrp == id) ? true : false;

        case PROC_TARGET_SESSION:
            return (cp->sid == id) ? true : false;

        default:
            abort();
            /* NOT REACHED */
            return false;
    }
}

// Returns the number of processes in the collection 'target', 'id'. Stores
// strong references to the first 'bufCount' of them in 'buf'.
static size_t _get_collection_members(ProcessManagerRef _Nonnull _Locked self, int target, pid_t id, ProcessRef _Nonnull * _Nullable buf, size_t bufCount)
{
    size_t count = 0;

    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        queue_for_each(&self->pid_table[i], queue_node_t, it,
            ProcessRef cp = proc_from_pid_qe(it);

            if (_is_collection_member(cp, target, id)) {
                if (count < bufCount) {
                    buf[count] = Process_Retain(cp);
                }
                count++;
            }
        )
    }

    return count;
}

// Returns strong references to all processes in the collection 'target', 'id'. Uses
// 'inline_procs' if they fit and allocates memory otherwise. Returns ESRCH if there
// are none.
static errno_t _copy_collection_members(ProcessManagerRef _Nonnull self, int target, pid_t id, ProcessRef _Nonnull * _Nonnull inline_procs, ProcessRef _Nonnull * _Nonnull * _Nonnull pOutProcs, size_t* _Nonnull pOutCount)
{
    decl_try_err();
    ProcessRef* procs = inline_procs;
    size_t count;

    mtx_lock(&self->mtx);
    count = _get_collection_members(self, target, id, NULL, 0);
    if (count > SIG_COLLECTION_INLINE_COUNT) {
        err = kalloc(sizeof(ProcessRef) * count, (void**)&procs);
    }
    if (err == EOK) {
        count = _get_collection_members(self, target, id, procs, count);
        if (count == 0) {
            err = ESRCH;
        }
    }
    mtx_unlock(&self->mtx);

    *pOutProcs = procs;
    *pOutCount = count;
    return err;
}

static errno_t _send_signal_to_proc_collection(ProcessManagerRef _Nonnull self, int target, const sig_dispatch_t* _Nonnull dp)
{
    decl_try_err();
    ProcessRef inline_procs[SIG_COLLECTION_INLINE_COUNT];
    ProcessRef* procs;
    size_t count;
    bool hasSuccess = false;
    errno_t first_err = EOK;

    err = _copy_collection_members(self, target, dp->rcvr.id, inline_procs, &procs, &count);
    if (err != EOK) {
        return err;
    }


    for (size_t i = 0; i < count; i++) {
        err = Process_ReceiveSignal(procs[i], &dp->sndr, SIG_TARGET_PROC, 0, dp->signo);
        if (err == EOK) {
            hasSuccess = true;
        }
        else if (first_err == EOK) {
            first_err = err;
        }

        Process_Release(procs[i]);
    }

    if (procs != inline_procs) {
        kfree(procs);
    }


    // We were able to send the signal to at least one guy -> we count the whole
    // operation as successful
    return (hasSuccess) ? EOK : first_err;
}

errno_t ProcessManager_SendSignal(ProcessManagerRef _Nonnull self, const sig_dispatch_t* _Nonnull dp)
{
    switch (dp->rcvr.target) {
        case SIG_TARGET_VCPU:
        case SIG_TARGET_VCPU_GROUP:
        case SIG_TARGET_PROC:
            return _send_signal_to_proc(self, dp);

        case SIG_TARGET_PROC_CHILDREN:
            return _send_signal_to_proc_collection(self, PROC_TARGET_CHILDREN, dp);

        case SIG_TARGET_PROC_GROUP:
            return _send_signal_to_proc_collection(self, PROC_TARGET_GROUP, dp);

        case SIG_TARGET_SESSION:
            return _send_signal_to_proc_collection(self, PROC_TARGET_SESSION, dp);

        default:
            return EINVAL;
    }
}

// Process events are delivered without holding our lock for the same reasons as
// signals.
static errno_t _send_event_to_proc(ProcessRef _Nonnull pp, uid_t uid, int event)
{
    const errno_t err = perm_check_proc_control(uid, Process_GetId(pp), Process_GetUserId(pp));

    if (err == EOK) {
        Process_ReceiveEvent(pp, event);
    }
    return err;
}

errno_t ProcessManager_SendEvent(ProcessManagerRef _Nonnull self, uid_t uid, int target, pid_t id, int event)
{
    decl_try_err();
    ProcessRef inline_procs[SIG_COLLECTION_INLINE_COUNT];
    ProcessRef* procs;
    size_t count;
    bool hasSuccess = false;
    errno_t first_err = EOK;

    if (event < PROC_EVT_MIN || event > PROC_EVT_MAX) {
        return EINVAL;
    }

    switch (target) {
        case PROC_TARGET_PROCESS: {
            ProcessRef pp = ProcessManager_CopyProcessForPid(self, id);

            if (pp == NULL) {
                return ESRCH;
            }
            err = _send_event_to_proc(pp, uid, event);
            Process_Release(pp);
            return err;
        }

        case PROC_TARGET_CHILDREN:
        case PROC_TARGET_GROUP:
        case PROC_TARGET_SESSION:
            break;

        default:
            return EINVAL;
    }


    err = _copy_collection_members(self, target, id, inline_procs, &procs, &count);
    if (err != EOK) {
        return err;
    }

    for (size_t i = 0; i < count; i++) {
        err = _send_event_to_proc(procs[i], uid, event);
        if (err == EOK) {
            hasSuccess = true;
        }
        else if (first_err == EOK) {
            first_err = err;
        }

        Process_Release(procs[i]);
    }

    if (procs != inline_procs) {
        kfree(procs);
    }

    // The operation is successful if at least one process has accepted the event
    return (hasSuccess) ? EOK : first_err;
}
