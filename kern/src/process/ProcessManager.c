// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessManager.h"
#include "ProcessPriv.h"
#include <assert.h>
#include <limits.h>
#include <ext/hash.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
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


struct matchres {
    ProcessRef _Nullable        p;
    proc_waitres_t* _Nonnull    r;
};

static errno_t _get_matching_state_of_process(ProcessManagerRef _Nonnull _Locked self, ProcessRef _Nonnull p, int mstate, struct matchres* _Nonnull res)
{
    const errno_t err = Process_GetMatchingState(p, mstate, res->r);

    if (err == EOK) {
        res->p = p;
    }
    return err;
}

static errno_t _get_status_for_pid_matching_state(ProcessManagerRef _Nonnull _Locked self, int mstate, pid_t ppid, pid_t pid, struct matchres* _Nonnull res)
{
    ProcessRef cp = _get_proc_by_pid(self, pid);

    if (cp && cp->ppid == ppid) {
        return _get_matching_state_of_process(self, cp, mstate, res);
    }

    return ECHILD;
}

static errno_t _get_status_for_pgrp_matching_state(ProcessManagerRef _Nonnull _Locked self, int mstate, pid_t ppid, pid_t pgrp, struct matchres* _Nonnull res)
{
    decl_try_err();
    ProcessRef pp = _get_proc_by_pid(self, ppid);
    size_t child_cnt = 0;

    if (pp == NULL) {
        return ESRCH;
    }

    queue_for_each(&pp->rel.children, queue_node_t, it,
        ProcessRef cp = proc_from_child_qe(it);

        if (cp->pgrp == pgrp) {
            child_cnt++;

            err = _get_matching_state_of_process(self, cp, mstate, res);
            if (err == EOK || err != EAGAIN) {
                return err;
            }
        }
    )

    return (child_cnt > 0) ? EAGAIN : ECHILD;
}

static errno_t _get_status_for_any_child_matching_state(ProcessManagerRef _Nonnull _Locked self, int mstate, pid_t ppid, struct matchres* _Nonnull res)
{
    ProcessRef pp = _get_proc_by_pid(self, ppid);

    if (pp == NULL) {
        return ESRCH;
    }
    if (queue_empty(&pp->rel.children)) {
        return ECHILD;
    }

    queue_for_each(&pp->rel.children, queue_node_t, it,
        ProcessRef cp = proc_from_child_qe(it);
        const errno_t err = _get_matching_state_of_process(self, cp, mstate, res);

        if (err == EOK || err != EAGAIN) {
            return err;
        }
    )

    return EAGAIN;
}

errno_t ProcessManager_GetStatusForProcessMatchingState(ProcessManagerRef _Nonnull self, int mstate, pid_t ppid, int match, pid_t id, proc_waitres_t* _Nonnull res)
{
    decl_try_err();
    struct matchres mr = {.p = NULL, .r = res};
    bool doRelease = false;

    switch (mstate) {
        case WAIT_FOR_ANY:
        case WAIT_FOR_RESUMED:
        case WAIT_FOR_SUSPENDED:
        case WAIT_FOR_TERMINATED:
            break;

        default:
            return EINVAL;
    }

    mtx_lock(&self->mtx);
    switch (match) {
        case WAIT_PID:
            err = _get_status_for_pid_matching_state(self, mstate, ppid, id, &mr);
            break;

        case WAIT_GROUP:
            err = _get_status_for_pgrp_matching_state(self, mstate, ppid, id, &mr);
            break;

        case WAIT_ANY:
            err = _get_status_for_any_child_matching_state(self, mstate, ppid, &mr);
            break;

        default:
            err = EINVAL;
            break;
    }

    // Reap the process if it has reached terminated state
    if (err == EOK && mr.p && mr.r->state == PROC_STATE_TERMINATED) {
        _deregister_process(self, mr.p);
        doRelease = true;
    }

    mtx_unlock(&self->mtx);

    if (doRelease) {
        // Drop our strong reference on the process after dropping our lock
        Process_Release(mr.p);
    }

    return err;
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

// Returns true if 'cp' is a member of the process collection that 'dp' targets.
static bool _is_collection_member(ProcessRef _Nonnull cp, const sig_dispatch_t* _Nonnull dp)
{
    switch (dp->rcvr.target) {
        case SIG_TARGET_PROC_CHILDREN:
            // kerneld is its own parent but not its own child
            return (cp->ppid == dp->rcvr.id && cp->pid != dp->rcvr.id) ? true : false;

        case SIG_TARGET_PROC_GROUP:
            return (cp->pgrp == dp->rcvr.id) ? true : false;

        case SIG_TARGET_SESSION:
            return (cp->sid == dp->rcvr.id) ? true : false;

        default:
            abort();
            /* NOT REACHED */
            return false;
    }
}

// Returns the number of processes in the collection that 'dp' targets. Stores
// strong references to the first 'bufCount' of them in 'buf'.
static size_t _get_collection_members(ProcessManagerRef _Nonnull _Locked self, const sig_dispatch_t* _Nonnull dp, ProcessRef _Nonnull * _Nullable buf, size_t bufCount)
{
    size_t count = 0;

    for (size_t i = 0; i < HASH_CHAIN_COUNT; i++) {
        queue_for_each(&self->pid_table[i], queue_node_t, it,
            ProcessRef cp = proc_from_pid_qe(it);

            if (_is_collection_member(cp, dp)) {
                if (count < bufCount) {
                    buf[count] = Process_Retain(cp);
                }
                count++;
            }
        )
    }

    return count;
}

static errno_t _send_signal_to_proc_collection(ProcessManagerRef _Nonnull self, const sig_dispatch_t* _Nonnull dp)
{
    decl_try_err();
    ProcessRef inline_procs[SIG_COLLECTION_INLINE_COUNT];
    ProcessRef* procs = inline_procs;
    size_t count;
    bool hasSuccess = false;
    errno_t first_err = EOK;

    mtx_lock(&self->mtx);
    count = _get_collection_members(self, dp, NULL, 0);
    if (count > SIG_COLLECTION_INLINE_COUNT) {
        err = kalloc(sizeof(ProcessRef) * count, (void**)&procs);
    }
    if (err == EOK) {
        count = _get_collection_members(self, dp, procs, count);
    }
    mtx_unlock(&self->mtx);

    if (err != EOK) {
        return err;
    }
    if (count == 0) {
        return ESRCH;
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
        case SIG_TARGET_PROC_GROUP:
        case SIG_TARGET_SESSION:
            return _send_signal_to_proc_collection(self, dp);

        default:
            return EINVAL;
    }
}
