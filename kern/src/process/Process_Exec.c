// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include "proc_img.h"
#include <assert.h>
#include <ext/string.h>
#include <kern/kalloc.h>
#include <process/ProcessManager.h>
#include <sched/vcpu.h>


// Returns the scheduling policy of a main vcpu
static void _proc_main_vcpu_policy(vcpu_policy_t* _Nonnull policy)
{
    policy->version = sizeof(vcpu_policy_t);
    policy->qos.grade = VCPU_QOS_INTERACTIVE;
    policy->qos.priority = VCPU_PRI_NORMAL;
}

errno_t Process_Exec(ProcessRef _Nonnull self, InodeRef _Nullable wdir, const char* _Nonnull execPath, const char* _Nullable argv[], const char* _Nullable env[])
{
    decl_try_err();
    proc_img_t* pimg = NULL;
    vcpu_t vcpu_to_resume = NULL;
    bool isExecing = false;
    bool hasFsopSnapshot = false;
    bool doCloseOnExec = false;
    FSOperation fsop_snapshot;

    if (execPath == NULL || *execPath == '\0') {
        return EINVAL;
    }

    mtx_lock(&self->mtx);

    // We only permit calling Process_Exec() from another process if that other
    // process is building us (thus there's no vcpu assigned to 'self' at this
    // point).
    assert(deque_empty(&self->vcpu_queue)
        || (!deque_empty(&self->vcpu_queue) && vcpu_current()->proc == self));


    if (_proc_is_terminating(self)) {
        throw(ECANCELED);
    }
    if ((self->flags & PROC_FLAG_EXECING) == PROC_FLAG_EXECING) {
        // Another vcpu is already replacing the process image. It aborts us
        throw(EBUSY);
    }
    if (self->ctx_base) {
        // We're replacing an existing image. Block other execs and vcpu
        // acquisitions until we're done. Otherwise two vcpus could abort each
        // other and then wait forever for the other one to go away.
        self->flags |= PROC_FLAG_EXECING;
        isExecing = true;
    }


    // Load the executable without holding our lock because this does disk I/O
    // and anyone who wants to send us a signal or look at us would have to wait
    // for it. Other vcpus may change our filesystem state meanwhile (e.g.
    // the working directory). So we load through a snapshot of it.
    try(Process_CaptureFSOperationStateWithDirectory(self, wdir, &fsop_snapshot));
    hasFsopSnapshot = true;
    mtx_unlock(&self->mtx);

    err = proc_img_create(&fsop_snapshot, wdir != NULL, execPath, argv, env, &pimg);
    if (err == EOK) {
        err = proc_img_load(pimg);
    }

    mtx_lock(&self->mtx);
    throw_iferr(err);

    if (_proc_is_terminating(self)) {
        // Termination was triggered while we were loading
        throw(ECANCELED);
    }


    if (self->ctx_base == NULL) {
        // No executable image exists at this point and thus this is the first
        // time we're doing a proc_exec() in this process. Acquire a new main
        // vcpu from scratch.
        assert(vcpu_current()->proc != self);
        vcpu_attr_t attr;

        attr.version = sizeof(vcpu_attr_t);
        attr.stack_size = PROC_DEFAULT_USER_STACK_SIZE;
        attr.group_id = VCPUID_MAIN_GROUP;
        _proc_main_vcpu_policy(&attr.policy);
        attr.flags = 0;

        self->next_avail_vcpuid = VCPUID_MAIN;
        try(_proc_acquire_vcpu(self, (vcpu_func_t)pimg->entry_point, pimg->ctx_base, &attr, &pimg->main_stack, 0, &vcpu_to_resume));
    }
    else {
        // We're replacing an existing executable image. The current vcpu will
        // become the new main vcpu.
        vcpu_t me_vp = vcpu_current();

        assert(me_vp->proc == self);

        // Destroy the existing process image
        _proc_abort_other_vcpus(self);

        mtx_unlock(&self->mtx);
        err = _proc_reap_vcpus(self, true);
        mtx_lock(&self->mtx);
        if (err != EOK) {
            // We were aborted (e.g. a vcpu called exit() or the process was
            // asked to terminate). The termination wins and we leave the
            // existing image alone. We'll be relinquished on the way out of
            // the system call.
            throw(err);
        }

        // Closing the handlers may take a while. We do it after we've dropped
        // our lock. All other vcpus are gone and no new one can be acquired
        // until we're done. Thus nobody can use the handlers meanwhile.
        doCloseOnExec = true;


        // Switch to the user stack of the new process image and reset it so that
        // we'll start executing the new process image once we return to user
        // space. Our old user stack is freed together with the old address space.
        // Note that the strings and vectors which were passed to the exec system
        // call may be stored there.
        me_vp->user_stack = pimg->main_stack;
        vcpu_reset_user_stack(me_vp, (vcpu_func_t)pimg->entry_point, pimg->ctx_base, (VoidFunc_0)uproc_relinquish_vcpu_self);
        

        // Rename this vcpu so that it will be known as the main vcpu 
        _proc_set_vcpu_id(self, me_vp, VCPUID_MAIN);
        self->next_avail_vcpuid = VCPUID_MAIN + 1;
        me_vp->group_id = VCPUID_MAIN_GROUP;


        // The user space data belongs to the old image. The new image must not
        // store an errno there before it has set up its own data
        me_vp->udata = 0;


        // The exception handlers point into the old image. Remove them so that
        // the new image starts out with the default exception handling
        const excpt_handler_t no_handler = {0};
        const int sps = preempt_disable();
        self->excpt_handler = no_handler;
        me_vp->excpt_handler = no_handler;
        preempt_restore(sps);


        // The new main vcpu starts out with the default main vcpu policy and
        // not the policy that the old image may have assigned to it
        vcpu_policy_t policy;
        _proc_main_vcpu_policy(&policy);
        vcpu_set_policy(me_vp, &policy);
    }


    // Take over the name and path of the new image. 'orig_path' may be stored in
    // the old address space. proc_img_destroy() frees our old path
    char* oldExecPath = self->exec_path;
    self->exec_path = pimg->exec_path;
    pimg->exec_path = oldExecPath;
    _proc_set_short_name(self, pimg->orig_path);


    // Free the old address space and switch to the new one 
    AddressSpace_AdoptMappingsFrom(&self->addr_space, &pimg->as);
    self->txt_base = pimg->txt_base;
    self->ctx_base = pimg->ctx_base;
    self->arg_size = pimg->arg_size;
    self->arg_strings = pimg->arg_strings;
    self->env_size = pimg->env_size;
    self->env_strings = pimg->env_strings;


catch:
    if (err == EOK && self->run_state == PROC_STATE_RUNNING && vcpu_to_resume) {
        vcpu_resume(vcpu_to_resume, false);
    }

    mtx_unlock(&self->mtx);


    // Everything below may do I/O and thus runs without holding our lock
    if (doCloseOnExec) {
        HandlerTable_CloseHandlersOnExec(&self->HandlerTable);
    }
    proc_img_destroy(pimg);
    if (hasFsopSnapshot) {
        FSOperation_Deinit(&fsop_snapshot);
    }


    // Allow other execs and vcpu acquisitions again. This is done last so that
    // no vcpu can be acquired while we're still closing handlers
    if (isExecing) {
        mtx_lock(&self->mtx);
        self->flags &= ~PROC_FLAG_EXECING;
        mtx_unlock(&self->mtx);
    }

    return err;
}
