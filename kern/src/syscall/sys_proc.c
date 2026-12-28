// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <filesystem/Inode.h>
#include <kpi/proc_event.h>
#include <kpi/process.h>
#include <process/ProcessManager.h>


SYSCALL_0(proc_self)
{
    return Process_GetId(vp->proc);
}

SYSCALL_7(proc_spawn, int wd, const char* _Nonnull path, const char* _Nullable * _Nullable argv, const char* _Nullable * _Nullable envp, const proc_spawnattr_t* _Nonnull attr, const proc_spawn_actions_t* _Nullable actions, proc_spawnres_t* _Nullable sres)
{
    decl_try_err();
    ProcessRef cp = NULL;
    InodeRef wdir = NULL;
    proc_spawnattr_t attr;
    size_t failedActionIndex = 0;
    int err_phase = SPAWN_PHASE_CREATE;
    pid_t cpid = 0;

    // Read the pointers once. They live in user space memory and another vcpu of
    // the calling process could change them while we're working
    const char* path = pa->path;
    const proc_spawnattr_t* pAttr = pa->attr;

    if (path == NULL || *path == '\0' || pAttr == NULL) {
        throw(EINVAL);
    }

    // Copy the spawn attributes once for the same reason
    attr = *pAttr;

    // 'wd' is a descriptor of the calling process. The new process doesn't have
    // it and thus we have to look it up on its behalf
    try(Process_AcquireWorkingDirectory(vp->proc, pa->wd, &wdir));


    err = Process_CreateUserChild(vp->proc, &attr, NULL, &cp);
    if (err == EOK) {
        if (pa->actions) {
            err_phase = SPAWN_PHASE_ACTIONS;
            err = Process_ApplyActions(cp, pa->actions, vp->proc, &failedActionIndex);
        }

        if (err == EOK) {
            err_phase = SPAWN_PHASE_EXEC;
            err = Process_Exec(cp, wdir, path, pa->argv, pa->envp);

            if (err == EOK) {
                // Register the new process with the process manager. This assigns a
                // unique PID to our new process
                err = ProcessManager_Register(gProcessManager, cp);

                if (err == EOK) {
                    // Pick up the pid now. The process may be reaped by another
                    // vcpu of ours once we've dropped our reference.
                    cpid = Process_GetId(cp);

                    if ((attr.flags & _SPAWN_SUSPENDED) == 0) {
                        // Note that this resume is silent because the fact that we
                        // start out suspended and then resume is more of an
                        // implementation detail than something that the parent
                        // cares about when they didn't ask for a suspended spawn.
                        Process_Continue(cp, _PROC_REASON_NONE, 0, false);
                    }
                }
                else {
                    // The registration validates the process group and session
                    // which come from the spawn attributes. The exec has already
                    // acquired the (suspended) main vcpu. Give it back.
                    err_phase = SPAWN_PHASE_CREATE;
                    Process_DiscardUnstartedVirtualProcessors(cp);
                }
            }
        }
    }
    Process_Release(cp);

catch:
    Inode_Relinquish(wdir);

    if (pa->sres) {
        if (err == EOK) {
            pa->sres->pid = cpid;
        }
        pa->sres->err_phase = err_phase;
        pa->sres->err_info = (int)failedActionIndex;
    }

    return err;
}

SYSCALL_4(proc_exec, int wd, const char* _Nonnull path, const char* _Nullable * _Nullable argv, const char* _Nullable * _Nullable envp)
{
    decl_try_err();
    InodeRef wdir = NULL;

    // Note that the system call arguments are gone once the exec has succeeded
    // because they are stored in the old address space
    if ((err = Process_AcquireWorkingDirectory(vp->proc, pa->wd, &wdir)) == EOK) {
        err = Process_Exec(vp->proc, wdir, pa->path, pa->argv, pa->envp);
        Inode_Relinquish(wdir);
    }
    return err;
}

SYSCALL_1(proc_exit, int code)
{
    Process_Terminate(vp->proc, PROC_REASON_EXITED, pa->code);
    /* NOT REACHED */
    return 0;
}

SYSCALL_5(proc_waitchild, int wstate, int match, pid_t id, int flags, proc_childstate_t* _Nonnull res)
{
    const int user_flags = PROC_WAIT_NONBLOCKING;

    if ((pa->flags & ~user_flags) != 0) {
        return EINVAL;
    }

    return ProcessManager_WaitForChildState(gProcessManager, vp->proc, pa->wstate, pa->match, pa->id, pa->flags, pa->res);
}

static errno_t _control_process(ProcessRef _Nonnull pp, pid_t pid, int op)
{
    decl_try_err();

    if (pid == PROC_SELF || pid == pp->pid) {
        Process_Control(pp, op);
        return EOK;
    }

    ProcessRef the_pp = ProcessManager_CopyProcessForPid(gProcessManager, pid);
    if (the_pp == NULL) {
        return ESRCH;
    }

    err = perm_check_proc_control(Process_GetUserId(pp), Process_GetId(the_pp), Process_GetUserId(the_pp));
    if (err == EOK) {
        Process_Control(the_pp, op);
    }
    Process_Release(the_pp);

    return err;
}

SYSCALL_1(proc_terminate, pid_t pid)
{
    return _control_process(vp->proc, pa->pid, kProcessControl_Terminate);
}

SYSCALL_1(proc_suspend, pid_t pid)
{
    return _control_process(vp->proc, pa->pid, kProcessControl_Suspend);
}

SYSCALL_1(proc_resume, pid_t pid)
{
    return _control_process(vp->proc, pa->pid, kProcessControl_Resume);
}

SYSCALL_3(proc_sendevent, int target, pid_t id, int event)
{
    ProcessRef pp = vp->proc;
    int target = pa->target;
    pid_t id = pa->id;

    switch (target) {
        case PROC_TARGET_PROCESS:
        case PROC_TARGET_CHILDREN:
            id = (id == PROC_SELF) ? pp->pid : id;
            break;

        case PROC_TARGET_PARENT:
            target = PROC_TARGET_PROCESS;
            id = pp->ppid;
            break;

        case PROC_TARGET_GROUP:
            id = (id == PROC_SELF) ? pp->pgrp : id;
            break;

        case PROC_TARGET_SESSION:
            id = (id == PROC_SELF) ? pp->sid : id;
            break;

        default:
            return EINVAL;
    }

    return ProcessManager_SendEvent(gProcessManager, Process_GetUserId(pp), target, id, pa->event);
}

SYSCALL_3(proc_info, pid_t pid, int flavor, proc_info_ref _Nonnull info)
{
    decl_try_err();
    ProcessRef pp = vp->proc;

    if (pa->pid == PROC_SELF || pa->pid == pp->pid) {
        err = Process_GetInfo(pp, pa->flavor, pa->info);
    }
    else {
        ProcessRef the_pp = ProcessManager_CopyProcessForPid(gProcessManager, pa->pid);

        if (the_pp) {
            err = Process_GetInfo(the_pp, pa->flavor, pa->info);
            Process_Release(the_pp);
        }
        else {
            err = ESRCH;
        }
    }

    return err;
}

// The command line, environment, working directory and path of a process may
// reveal private information. Only the owner of a process and root may look at
// them. Everybody may look at the name of a process.
static errno_t _check_property_access(ProcessRef _Nonnull pp, ProcessRef _Nonnull the_pp, int flavor)
{
    switch (flavor) {
        case PROC_PROP_CMDLINE:
        case PROC_PROP_ENVIRON:
        case PROC_PROP_CWD:
        case PROC_PROP_PATH:
            return perm_check_proc_control(Process_GetUserId(pp), Process_GetId(the_pp), Process_GetUserId(the_pp));

        default:
            return EOK;
    }
}

SYSCALL_4(proc_property, pid_t pid, int flavor, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    const int flavor = pa->flavor;

    if (pa->pid == PROC_SELF || pa->pid == pp->pid) {
        err = Process_GetProperty(pp, flavor, pa->buf, pa->bufSize);
    }
    else {
        ProcessRef the_pp = ProcessManager_CopyProcessForPid(gProcessManager, pa->pid);

        if (the_pp) {
            err = _check_property_access(pp, the_pp, flavor);
            if (err == EOK) {
                err = Process_GetProperty(the_pp, flavor, pa->buf, pa->bufSize);
            }
            Process_Release(the_pp);
        }
        else {
            err = ESRCH;
        }
    }

    return err;
}

SYSCALL_1(proc_setcwd, const char* _Nonnull path)
{
    return Process_SetWorkingDirectoryPath(vp->proc, pa->path);
}

SYSCALL_1(proc_setumask, fs_perms_t umask)
{
    Process_SetUMask(vp->proc, pa->umask);
    return EOK;
}

SYSCALL_2(proc_setowner, uid_t uid, gid_t gid)
{
    return Process_SetOwner(vp->proc, pa->uid, pa->gid);
}

SYSCALL_3(proc_schedparam, pid_t pid, int type, int* _Nonnull param)
{
    decl_try_err();
    ProcessRef pp = vp->proc;

    if (pa->pid == PROC_SELF || pa->pid == pp->pid) {
        err = Process_GetSchedParam(pp, pa->type, pa->param);
    }
    else {
        ProcessRef the_pp = ProcessManager_CopyProcessForPid(gProcessManager, pa->pid);

        if (the_pp) {
            err = Process_GetSchedParam(the_pp, pa->type, pa->param);
            Process_Release(the_pp);
        }
        else {
            err = ESRCH;
        }
    }

    return err;
}

SYSCALL_3(proc_setschedparam, pid_t pid, int type, int* _Nonnull param)
{
    decl_try_err();
    ProcessRef pp = vp->proc;

    if (pa->pid == PROC_SELF || pa->pid == pp->pid) {
        err = Process_SetSchedParam(pp, pa->type, pa->param);
    }
    else {
        ProcessRef the_pp = ProcessManager_CopyProcessForPid(gProcessManager, pa->pid);

        if (the_pp) {
            err = perm_check_proc_control(Process_GetUserId(pp), Process_GetId(the_pp), Process_GetUserId(the_pp));
            if (err == EOK) {
                err = Process_SetSchedParam(the_pp, pa->type, pa->param);
            }
            Process_Release(the_pp);
        }
        else {
            err = ESRCH;
        }

    }

    return err;
}

SYSCALL_2(proc_vcpus, vcpuid_t* _Nonnull buf, size_t bufSize)
{
    int hasMore;
    const errno_t err = Process_GetVirtualProcessorIds(vp->proc, pa->buf, pa->bufSize, &hasMore);

    return syscall_result(err, hasMore);
}
