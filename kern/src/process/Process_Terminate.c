// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "ProcessPriv.h"
#include "ProcessManager.h"
#include <assert.h>
#include <kern/kernlib.h>
#include <kern/log.h>


// Operations that are mutual exclusive in the context of terminating a process:
// - exit
// - spawn child
// - exec
// - acquire vcpu
// - relinquish vcpu
// - distribute process level signal to vcpu(s)
// Exclusion is provided by 'mtx'. One important factor here is that exit and exec
// send SIG_FORCE_QUIT to the vcpus in the process and they do this while holding 'mtx'.
// Thus operation like 'spawn child', 'acquire vcpu' should take 'mtx' and then
// check whether SIG_FORCE_QUIT is pending. If it is return with ECANCELED since the vcpu is
// in the process of getting shot down.
//
// Possible termination paths:
//
// exit(): calls Process_Terminate() directly and the exiting vcpu becomes the
//          termination coordinator.
//
// SIG_FORCE_QUIT: if sent to the process, it triggers process termination by
//          making the first vcpu in the process the termination coordinator.
//          The process then forwards the SIG_FORCE_QUIT to this vcpu which then
//          calls Process_Terminate() from its syscall bottom half.
//
// proc_terminate() system call and the default action of a process event: work the
//          same way as a SIG_FORCE_QUIT that is sent to the process. The reason is
//          remembered in the process until the coordinator picks it up.
//

// Initiate an abort of every vcpu in the process that isn't the running vcpu.
void _proc_abort_other_vcpus(ProcessRef _Nonnull _Locked self)
{
    vcpu_t me_vp = vcpu_current();

    deque_for_each(&self->vcpu_queue, deque_node_t, it,
        vcpu_t cvp = vcpu_from_owner_qe(it);

        if (cvp != me_vp) {
            vcpu_send_signal(cvp, SIG_FORCE_QUIT);
        }
    )
}

// Block the caller until all vcpus in the process (except the caller) have
// relinquished themselves and are no longer accessing the process object.
// An abortable reap returns EABORTED if the caller is aborted while waiting.
// Exec uses this because a terminator may abort it while it waits for the other
// vcpus and the terminator in turn waits for the exec'ing vcpu to relinquish.
errno_t _proc_reap_vcpus(ProcessRef _Nonnull self, bool abortable)
{
    bool done = false;

    assert(vcpu_current()->proc == self);

    while (!done) {
        vcpu_yield();

        if (abortable) {
            const int sps = preempt_disable();
            const errno_t err = vcpu_testabort_np();
            preempt_restore(sps);

            if (err != EOK) {
                return err;
            }
        }

        mtx_lock(&self->mtx);
        if (self->vcpu_count == 1) {
            done = true;
        }
        mtx_unlock(&self->mtx);
    }

    return EOK;
}

// Zombify the process by freeing resources we no longer need at this point. The
// calling VP is the only one left touching the process. So this is safe.
// Note that other processes may still query our properties. Process_GetProperty()
// does not touch the freed resources once PROC_FLAG_TERMINATING is set.
static void _proc_zombify(ProcessRef _Nonnull self)
{
    HandlerTable_CloseAll(&self->HandlerTable);
    _proc_release_fs_state(self);
    AddressSpace_UnmapAll(&self->addr_space);
}

bool _proc_is_terminating(ProcessRef _Nonnull _Locked self)
{
    return ((self->flags & PROC_FLAG_TERMINATING) == PROC_FLAG_TERMINATING) ? true : false;
}

void _proc_trigger_termination(ProcessRef _Nonnull _Locked self, int reason, int arg)
{
    if (self->terminator_vcpu) {
        // termination is already in progress
        return;
    }
    if (deque_empty(&self->vcpu_queue)) {
        // No vcpu that could coordinate the termination. A registered process
        // always has at least one vcpu until it is terminating, so this should
        // not happen
        return;
    }

    self->termination_reason = reason;
    self->termination_arg = arg;
    self->terminator_vcpu = vcpu_from_owner_qe(self->vcpu_queue.first);

    vcpu_send_signal(self->terminator_vcpu, SIG_FORCE_QUIT);
    vcpu_resume(self->terminator_vcpu, true);
}

void Process_TriggerTermination(ProcessRef _Nonnull self, int reason, int arg)
{
    mtx_lock(&self->mtx);
    if (!_proc_is_terminating(self)) {
        _proc_trigger_termination(self, reason, arg);
    }
    mtx_unlock(&self->mtx);
}

_Noreturn void Process_Terminate(ProcessRef _Nonnull self, int reason, int arg)
{
    // We do not allow terminating the root process
    if (self->pid == PID_KERNELD) {
        abort();
    }

    // The system can't go on without systemd. It exits if it is unable to start the
    // user space part of the OS
    if (self->pid == PID_SYSTEMD) {
        static const char* what[6] = {"", "exit code", "signal", "exception", "forced", "event"};
        static char log_tail[512];

        // systemd explains in the log why it has given up
        log_copy_tail(log_tail, sizeof(log_tail));
        fatal("Fatal Error: systemd terminated: %s %d\n\n%s", what[reason], arg, log_tail);
        /* NOT REACHED */
    }

    // the vcpu executing this code must belong to the process we're trying to
    // terminate
    if (vcpu_current()->proc != self) {
        abort();
    }


    mtx_lock(&self->mtx);
    if (_proc_is_terminating(self)) {
        mtx_unlock(&self->mtx);
        // We're in the process of terminating the process and this isn't the
        // first vcpu calling Process_Terminate(). Just relinquish at this point
        // since this is what we're expected to do anyway.
        Process_RelinquishCurrentVirtualProcessor(self);
        /* NOT REACHED */
        return;
    }


    // This is the first vcpu going through Process_Terminate(). It will act as
    // the process terminator.
    // Take it out from the vcpu list and tell all other vcpus in the process
    // to relinquish.
    self->flags |= PROC_FLAG_TERMINATING;
    self->terminator_vcpu = vcpu_current();

    _proc_abort_other_vcpus(self);
    mtx_unlock(&self->mtx);


    (void)_proc_reap_vcpus(self, false);

    ProcessManager_TerminateChildren(gProcessManager, self);
    _proc_zombify(self);

    // Detach myself from the process and enter the terminated state in one go.
    // The process may be reaped and freed as soon as this function returns: by
    // the function itself if the parent doesn't observe us and by the parent
    // otherwise.
    vcpu_t me_vp = vcpu_current();
    const pid_t ppid = self->ppid;
    const bool isObserved = ProcessManager_PublishTermination(gProcessManager, self, me_vp, reason, arg);
    // Do not touch 'self' anymore from here on

    if (isObserved) {
        _proc_send_sigchild(ppid);
    }


    // Finally relinquish myself
    _proc_relinquish_detached_vcpu(me_vp);
    /* NOT REACHED */
}
