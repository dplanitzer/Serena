// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include "kerneld.h"
#include <assert.h>
#include <string.h>
#include <filemanager/FileHierarchy.h>
#include <kern/kalloc.h>
#include <kpi/dir.h>


static void _proc_deinit(ProcessRef _Nonnull self)
{
    HandlerTable_Deinit(&self->HandlerTable);
    _proc_release_fs_state(self);
    _proc_destroy_sigroutes(self);
    wq_deinit(&self->siwa_queue);
    wq_deinit(&self->clk_wait_queue);
    AddressSpace_Deinit(&self->addr_space);
    self->ctx_base = NULL;

    self->pid = 0;
    self->ppid = 0;

    mtx_deinit(&self->fs_mtx);
    mtx_deinit(&self->mtx);
}

ProcessRef _Nonnull Process_Retain(ProcessRef _Nonnull self)
{
    rc_retain(&self->retainCount);
    return self;
}

void Process_Release(ProcessRef _Nullable self)
{
    if (self && rc_release(&self->retainCount)) {
        _proc_deinit(self);
        kfree(self);
    }
}

pid_t Process_GetId(ProcessRef _Nonnull self)
{
    return self->pid;
}

pid_t Process_GetParentId(ProcessRef _Nonnull self)
{
    return self->ppid;
}

pid_t Process_GetSessionId(ProcessRef _Nonnull self)
{
    return self->sid;
}

errno_t Process_SetExceptionHandler(ProcessRef _Nonnull self, const excpt_handler_t* _Nullable handler, excpt_handler_t* _Nullable old_handler)
{
    if (handler == NULL || handler->func == NULL) {
        return EINVAL;
    }

    //XXX not great. Use suitable atomic functions instead
    const int sps = preempt_disable();
    if (old_handler) {
        *old_handler = self->excpt_handler;
    }
    self->excpt_handler = *handler;
    preempt_restore(sps);

    return EOK;
}

void Process_GetExceptionHandler(ProcessRef _Nonnull self, excpt_handler_t* _Nonnull handler)
{
    const int sps = preempt_disable();
    *handler = self->excpt_handler;
    preempt_restore(sps);
}

errno_t Process_GetSchedParam(ProcessRef _Nonnull self, int type, int* _Nonnull param)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    switch (type) {
        case SCHED_QUANTUM_BOOST:
            *param = self->quantum_boost;
            break;

        case SCHED_NICE:
            *param = self->sched_nice;
            break;

        default:
            err = EINVAL;
            break;
    }
    mtx_unlock(&self->mtx);

    return err;
}

errno_t Process_SetSchedParam(ProcessRef _Nonnull self, int type, const int* _Nonnull param)
{
    decl_try_err();
    bool hasChanged = false;

    // 'param' may point to user space memory. Read it exactly once. The clamp
    // macros evaluate their argument more than once and another vcpu could
    // change the value between those reads
    const int value = *param;

    mtx_lock(&self->mtx);
    switch (type) {
        case SCHED_QUANTUM_BOOST: {
            const int new_boost = VCPU_CLAMPED_QUANTUM_BOOST(value);
            hasChanged = new_boost != self->quantum_boost;
            self->quantum_boost = new_boost;
            break;
        }

        case SCHED_NICE: {
            const int new_nice = VCPU_CLAMPED_NICE_PRIORITY(value);
            hasChanged = new_nice != self->sched_nice;
            self->sched_nice = new_nice;
            break;
        }

        default:
            err = EINVAL;
            break;
    }

    if (err == EOK && hasChanged) {
        deque_for_each(&self->vcpu_queue, deque_node_t, it,
            vcpu_t cvp = vcpu_from_owner_qe(it);
            const int sps = preempt_disable();

            switch (type) {
                case SCHED_QUANTUM_BOOST:
                    vcpu_set_quantum_boost_np(cvp, self->quantum_boost);
                    break;

                case SCHED_NICE:
                    vcpu_set_nice_np(cvp, self->sched_nice);
                    break;
            }

            vcpu_on_sched_param_changed_np(cvp);
            preempt_restore(sps);
        );
    }
    mtx_unlock(&self->mtx);

    return err;
}

// 'bufSize' has to be >= 1
static errno_t _proc_path(ProcessRef _Nonnull self, char* _Nonnull buf, size_t bufSize)
{
    const char* arg0 = (self->ctx_base) ? self->ctx_base->argv[0] : NULL;

    return strtobuf(buf, bufSize, (arg0) ? arg0 : "");
}

// Returns the filename component of argv[0]. Returns "" if there is no argv[0].
static const char* _Nonnull _proc_filename(ProcessRef _Nonnull self)
{
    const char* arg0 = (self->ctx_base) ? self->ctx_base->argv[0] : NULL;
    const char* lpc = (arg0) ? strrchr(arg0, '/') : NULL;
    const char* fname = (lpc) ? lpc + 1 : arg0;

    return (fname) ? fname : "";
}

void _proc_set_short_name(ProcessRef _Nonnull _Locked self)
{
    const char* fname = _proc_filename(self);
    size_t i = 0;

    while (i < PROC_SHORT_NAME_SIZE - 1 && fname[i] != '\0') {
        self->short_name[i] = fname[i];
        i++;
    }
    self->short_name[i] = '\0';
}

// Returns true if the process is a zombie (PROC_STATE_TERMINATED) or on its way
// to becoming one. _proc_zombify() frees the address space, filesystem state and
// handlers before the process enters PROC_STATE_TERMINATED. PROC_FLAG_TERMINATING
// is set (with 'mtx' held) before that happens and it covers this window.
static bool _proc_is_zombie(ProcessRef _Nonnull self)
{
    return (self->run_state == PROC_STATE_TERMINATED || _proc_is_terminating(self)) ? true : false;
}

// 'bufSize' has to be >= 1
static errno_t _proc_name(ProcessRef _Nonnull self, char* _Nonnull buf, size_t bufSize)
{
    if (_proc_is_zombie(self)) {
        // The address space and thus argv[0] is gone
        return strtobuf(buf, bufSize, self->short_name);
    }

    return strtobuf(buf, bufSize, _proc_filename(self));
}

// Returns the properties of a zombie process. Its address space, filesystem state
// and handlers are gone. The short name is the only property that survives.
// 'bufSize' has to be >= 1
static errno_t _proc_zombie_property(ProcessRef _Nonnull _Locked self, int flavor, char* _Nonnull buf, size_t bufSize)
{
    switch (flavor) {
        case PROC_PROP_NAME:
            return _proc_name(self, buf, bufSize);

        case PROC_PROP_CWD:
        case PROC_PROP_PATH:
        case PROC_PROP_CMDLINE:
        case PROC_PROP_ENVIRON:
            *buf = '\0';
            return EOK;

        default:
            return EINVAL;
    }
}

// Copies a list of consecutive NUL-terminated strings that ends with an empty
// string to 'buf'. A process without arguments or environment (e.g. kerneld)
// has a size of 0 and we return just the empty string that ends the list.
// 'bufSize' is at least 1.
static errno_t _proc_copy_string_list(const char* _Nullable strs, size_t size, char* _Nonnull buf, size_t bufSize)
{
    if (size == 0) {
        *buf = '\0';
        return EOK;
    }
    if (bufSize < size) {
        *buf = '\0';
        return ERANGE;
    }

    memcpy(buf, strs, size);
    return EOK;
}

errno_t Process_GetNameUnlocked(ProcessRef _Nonnull self, char* _Nonnull buf, size_t bufSize)
{
    return _proc_name(self, buf, bufSize);
}

// Upper bound for the number of vcpus we look at. The vcpu queue may be damaged
// if the kernel has crashed and we don't want to loop forever in this case.
#define MAX_VCPUS_TO_SEARCH 512

static bool _is_stack_address(const stk_t* _Nonnull stk, const void* _Nullable addr)
{
    return (stk->base && (uintptr_t)addr >= (uintptr_t)stk->base && (uintptr_t)addr - (uintptr_t)stk->base < stk->size) ? true : false;
}

bool Process_GetMemoryInfoUnlocked(ProcessRef _Nonnull self, const void* _Nullable addr, proc_mem_info_t* _Nonnull info)
{
    const uintptr_t a = (uintptr_t)addr;
    char* base;
    size_t size;

    info->pid = self->pid;
    info->name = self->short_name;
    info->vcpuid = 0;

    // Look at the stacks first because user stacks are part of the address space
    const deque_node_t* np = self->vcpu_queue.first;

    for (int n = 0; np && n < MAX_VCPUS_TO_SEARCH; n++) {
        const vcpu_t vp = vcpu_from_owner_qe(np);
        const bool is_ustk = _is_stack_address(&vp->user_stack, addr);

        if (is_ustk || _is_stack_address(&vp->kernel_stack, addr)) {
            info->kind = (is_ustk) ? PROC_MEM_USER_STACK : PROC_MEM_KERNEL_STACK;
            info->base = (is_ustk) ? vp->user_stack.base : vp->kernel_stack.base;
            info->offset = a - (uintptr_t)info->base;
            info->vcpuid = vp->id;
            return true;
        }

        np = np->next;
    }


    if (AddressSpace_FindBlockUnlocked(&self->addr_space, addr, &base, &size)) {
        const uintptr_t txt = (uintptr_t)self->txt_base;

        if (txt >= (uintptr_t)base && txt - (uintptr_t)base < size && a >= txt) {
            info->kind = PROC_MEM_PROGRAM;
            info->base = self->txt_base;
        }
        else {
            info->kind = PROC_MEM_OTHER;
            info->base = base;
        }
        info->offset = a - (uintptr_t)info->base;
        return true;
    }

    return false;
}

errno_t Process_GetProperty(ProcessRef _Nonnull self, int flavor, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();

    if (bufSize < 1) {
        return ERANGE;
    }

    if (flavor == PROC_PROP_CWD) {
        // Turning the working directory into a path does disk I/O. Do it on a
        // snapshot of the filesystem state and without holding our lock
        FSOperation fsop;

        if (Process_CaptureFSOperationState(self, FD_CWD, &fsop) == EOK) {
            err = FSOperation_GetWorkingDirectoryPath(&fsop, buf, bufSize);
            FSOperation_Deinit(&fsop);
        }
        else {
            // A zombie has no working directory anymore
            *buf = '\0';
        }
        return err;
    }

    mtx_lock(&self->mtx);

    if (_proc_is_zombie(self)) {
        err = _proc_zombie_property(self, flavor, buf, bufSize);
        mtx_unlock(&self->mtx);
        return err;
    }

    switch (flavor) {
        case PROC_PROP_PATH:
            err = _proc_path(self, buf, bufSize);
            break;

        case PROC_PROP_NAME:
            err = _proc_name(self, buf, bufSize);
            break;

        case PROC_PROP_CMDLINE:
            err = _proc_copy_string_list(self->arg_strings, self->arg_size, buf, bufSize);
            break;

        case PROC_PROP_ENVIRON:
            err = _proc_copy_string_list(self->env_strings, self->env_size, buf, bufSize);
            break;

        default:
            err = EINVAL;
            break;
    }

    mtx_unlock(&self->mtx);

    return err;
}

// Returns a copy of the receiver's information.
errno_t Process_GetInfo(ProcessRef _Nonnull self, int flavor, proc_info_ref _Nonnull info)
{
    decl_try_err();

    mtx_lock(&self->mtx);

    switch (flavor) {
        case PROC_INFO_BASIC: {
            proc_basic_info_t* ip = info;

            ip->pid = self->pid;
            ip->ppid = self->ppid;
            ip->pgrp = self->pgrp;
            ip->sid = self->sid;

            mtx_lock(&self->fs_mtx);
            const uid_t uid = self->ruid;
            const gid_t gid = self->rgid;
            const fs_perms_t umask = self->fs_umask;
            mtx_unlock(&self->fs_mtx);

            ip->uid = uid;
            ip->gid = gid;
            ip->umask = umask;
            
            ip->run_state = self->run_state;
            ip->flags = 0;
            
            ip->vcpu_count = self->vcpu_count;
            ip->vcpu_lifetime_count = self->vcpu_lifetime_count;
            ip->vcpu_waiting_count = self->vcpu_waiting_count;
            ip->vm_size = AddressSpace_GetVirtualSize(&self->addr_space);
            if (_proc_is_zombie(self)) {
                // The command line and environment are gone
                ip->cmdline_size = 0;
                ip->env_size = 0;
            }
            else {
                ip->cmdline_size = self->arg_size;
                ip->env_size = self->env_size;
            }
            break;
        }

        case PROC_INFO_TIMES: {
            proc_times_info_t* ip = info;

            // usr/sys/wait_ticks are the totals across all former and current
            // vcpus. They stay valid after the process has terminated
            ip->creation_time = self->creation_time;
            clock_ticks2time(g_mono_clock, self->usr_ticks, &ip->user_time);
            clock_ticks2time(g_mono_clock, self->sys_ticks, &ip->system_time);
            clock_ticks2time(g_mono_clock, self->wait_ticks, &ip->wait_time);
            break;
        }

        case PROC_INFO_IDS: {
            proc_ids_info_t* ip = info;

            ip->pid = self->pid;
            ip->ppid = self->ppid;
            ip->pgrp = self->pgrp;
            ip->sid = self->sid;
            break;
        }

        case PROC_INFO_USER: {
            proc_user_info_t* ip = info;

            ip->uid = Process_GetUserId(self);
            ip->gid = Process_GetGroupId(self);
            break;
        }

        default:
            err = EINVAL;
            break;
    }

    mtx_unlock(&self->mtx);

    return err;
}

// Suspend all vcpus in the process if the process is currently in running state.
// Otherwise does nothing. Nesting is not supported.
void _proc_stop(ProcessRef _Nonnull _Locked self, int reason, int arg, bool notify_parent)
{
    vcpu_t this_vp = vcpu_current();

    if (self->run_state != PROC_STATE_RUNNING) {
        return;
    }

    _proc_set_state(self, PROC_STATE_STOPPED, reason, arg);


    // There are two possible ways that suspension may be done:
    // *) A vcpu that is NOT part of the process triggers suspension:
    //      -- all vcpus are suspended in a single atomic block
    //      -- no suspension coordinator is recorded
    //      -- we guarantee that all vcpus are suspended once we drop the proc lock
    // *) A vcpu that belongs to the process triggers suspension:
    //      -- all vcpus except the triggering one are suspended in a single atomic block
    //      -- the triggering vcpu is recorded as the suspension coordinator inside the atomic block
    //      -- the triggering vcpu is suspended after dropping the proc lock
    if (this_vp->proc != self) {
        // we can do the suspend in a single step if the vcpu that is triggering
        // the suspend is not part of the process 'self'
        this_vp = NULL;
    }
    self->stopper_vcpu = this_vp;


    // suspend all vcpus except the one that is executing this function
    deque_for_each(&self->vcpu_queue, deque_node_t, it,
        vcpu_t cvp = vcpu_from_owner_qe(it);

        if (cvp != this_vp) {
            vcpu_suspend(cvp);
        }
    )


    if (notify_parent || this_vp) {
        // Drop the lock to notify the parent because the notification goes
        // through the process manager and it locks the parent.
        // If the vcpu that is triggering the suspend is a member of the process
        // 'self', then we've suspended all other vcpus above and we're now
        // suspending this vcpu. Suspend it with the lock dropped and reacquire
        // the lock once the suspend returns since the caller expects the mutex
        // locked. Note that the parent may continue us before we got suspended.
        // _proc_continue() waits for our suspension in this case.
        mtx_unlock(&self->mtx);
        if (notify_parent) {
            _proc_notify_parent(self->ppid);
        }
        if (this_vp) {
            vcpu_suspend(this_vp);
        }
        mtx_lock(&self->mtx);
    }

    // Another vcpu of the process may have become the stop coordinator while we
    // didn't hold the lock
    if (self->stopper_vcpu == this_vp) {
        self->stopper_vcpu = NULL;
    }
}

// Resume all vcpus in the process if the process is currently in stopped state.
// Otherwise does nothing.
void _proc_continue(ProcessRef _Nonnull _Locked self, int reason, int arg, bool notify_parent)
{
    if (self->run_state != PROC_STATE_STOPPED) {
        return;
    }

    // see the explanation in _proc_stop(): wait until the suspension coordinator
    // is suspended before proceeding with the resume. This is not necessary if
    // no suspension coordinator has been recorded.
    if (self->stopper_vcpu) {
        vcpu_await_suspension(self->stopper_vcpu);
    }


    _proc_set_state(self, PROC_STATE_RUNNING, reason, arg);


    deque_for_each(&self->vcpu_queue, deque_node_t, it,
        vcpu_t cvp = vcpu_from_owner_qe(it);

        vcpu_resume(cvp, false);
    )


    if (notify_parent) {
        // Drop the lock because the notification goes through the process
        // manager and it locks the parent
        mtx_unlock(&self->mtx);
        _proc_notify_parent(self->ppid);
        mtx_lock(&self->mtx);
    }
}

void Process_Stop(ProcessRef _Nonnull self, int reason, int arg, bool notify_parent)
{
    mtx_lock(&self->mtx);
    _proc_stop(self, reason, arg, notify_parent);
    mtx_unlock(&self->mtx);
}

void Process_Continue(ProcessRef _Nonnull self, int reason, int arg, bool notify_parent)
{
    mtx_lock(&self->mtx);
    _proc_continue(self, reason, arg, notify_parent);
    mtx_unlock(&self->mtx);
}
