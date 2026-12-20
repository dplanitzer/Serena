//
//  Process_Create.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/12/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "ProcessPriv.h"
#include "ProcessManager.h"
#include <assert.h>
#include <filemanager/FileHierarchy.h>
#include <kern/kalloc.h>
#include <kpi/uid.h>


void Process_Init(ProcessRef _Nonnull self, ProcessRef _Locked _Nullable parent, bool isUser, FileHierarchyRef _Nonnull fh, InodeRef _Nonnull pRootDir, InodeRef _Nonnull pWorkingDir)
{
    uid_t uid;
    gid_t gid;
    fs_perms_t umask;

    mtx_init(&self->mtx);
    AddressSpace_Init(&self->addr_space);

    self->retainCount = RC_INIT;
    self->run_state = PROC_STATE_STOPPED;
    self->run_state_reason.reason = _WAIT_REASON_NONE;
    self->pid = 0;
    self->sig_routes = DEQUE_INIT;
    self->short_name[0] = '\0';

    if (isUser) {
        self->flags |= PROC_FLAG_USER;
    }


    if (parent) {
        self->ppid = parent->pid;
        self->pgrp = parent->pgrp;
        self->sid = parent->sid;

        uid = parent->fm.ruid;
        gid = parent->fm.rgid;
        umask = parent->fm.umask;
    }
    else {
        // kerneld
        self->ppid = PID_KERNELD;
        self->pgrp = 0;
        self->sid = 0;

        uid = UID_ROOT;
        gid = GID_ROOT;
        umask = fs_perms_from_octal(0022); 
    }


    self->vcpu_queue = DEQUE_INIT;
    self->next_avail_vcpuid = VCPUID_MAIN;
    
    HandlerTable_Init(&self->HandlerTable);

    clock_gettime(g_mono_clock, &self->creation_time);

    wq_init(&self->clk_wait_queue);
    wq_init(&self->siwa_queue);
   
    FileManager_Init(&self->fm, fh, uid, gid, pRootDir, pWorkingDir, umask);
}

errno_t Process_CreateUserChild(ProcessRef _Nonnull self, const proc_spawnattr_t* _Nonnull pAttr, FileHierarchyRef _Nullable ovrFh, ProcessRef _Nullable * _Nonnull pOutChild)
{
    decl_try_err();
    ProcessRef cp = NULL;
    InodeRef rootDir = NULL;
    InodeRef workDir = NULL;
    proc_spawnattr_t a;
    const proc_spawnattr_t* attr = &a;

    mtx_lock(&self->mtx);

    // Copy the spawn attributes before we look at them. They may live in user
    // space memory and another vcpu of the calling process could change them
    // between our validation and our use of them.
    if (pAttr == NULL) {
        throw(EINVAL);
    }
    a = *pAttr;


    // Validate the spawn attributes and bail out if something is wrong
    if (attr->version < _SPAWNATTR_VERSION) {
        throw(EINVAL);
    }
    if (attr->type < SPAWN_GROUP_MEMBER || attr->type > SPAWN_SESSION_LEADER) {
        throw(EINVAL);
    }
    if ((attr->flags & (_SPAWN_UID|_SPAWN_GID)) != 0 && FileManager_GetRealUserId(&self->fm) != UID_ROOT) {
        throw(EPERM);
    }
    if (((attr->flags & _SPAWN_UID) == _SPAWN_UID && attr->uid == (uid_t)-1)
        || ((attr->flags & _SPAWN_GID) == _SPAWN_GID && attr->gid == (gid_t)-1)) {
        // -1 means "leave unchanged" in fs_setowner() and is not a valid id
        throw(EINVAL);
    }


    // Just return if we're already scheduled for termination
    if (_proc_is_terminating(self)) {
        throw(ECANCELED);
    }


    // Create the new process and let it inherit its basic state from us (the parent)
    FileHierarchyRef fh = (ovrFh) ? ovrFh : self->fm.fileHierarchy;
    rootDir = (ovrFh) ? FileHierarchy_AcquireRootDirectory(ovrFh) : Inode_Reacquire(self->fm.rootDirectory);
    workDir = (ovrFh) ? FileHierarchy_AcquireRootDirectory(ovrFh) : Inode_Reacquire(self->fm.workingDirectory);

    try(kalloc_cleared(sizeof(Process), (void**)&cp));
    Process_Init(cp, self, true, fh, rootDir, workDir);


    // Now override the inherited state based on the spawn attributes
    if ((attr->flags & _SPAWN_UMASK) == _SPAWN_UMASK) {
        cp->fm.umask = attr->umask & 0777;
    }
    if ((attr->flags & _SPAWN_UID) == _SPAWN_UID) {
        cp->fm.ruid = attr->uid;
    }
    if ((attr->flags & _SPAWN_GID) == _SPAWN_GID) {
        cp->fm.rgid = attr->gid;
    }

    switch (attr->type) {
        case SPAWN_GROUP_MEMBER:
            if (attr->pgrp > 0) {
                // ProcessManager_Register() will atomically validate that this
                // group exists and that it belongs to our session
                cp->pgrp = attr->pgrp;
            }
            break;

        case SPAWN_GROUP_LEADER:
            cp->pgrp = 0;
            break;

        case SPAWN_SESSION_LEADER:
            cp->pgrp = 0;
            cp->sid = 0;
            break;
    }

    if (attr->quantum_boost > 0) {
        cp->quantum_boost = VCPU_CLAMPED_QUANTUM_BOOST(attr->quantum_boost);
    }
    if (attr->nice > 0) {
        cp->sched_nice = VCPU_CLAMPED_NICE_PRIORITY(attr->nice);
    }


catch:
    Inode_Relinquish(workDir);
    Inode_Relinquish(rootDir);

    mtx_unlock(&self->mtx);

    if (err == EOK) {
        *pOutChild = cp;
    }
    else {
        kfree(cp);
        *pOutChild = NULL;
    }

    return err;
}

errno_t Process_ApplyActions(ProcessRef _Nonnull self, const proc_spawn_actions_t* _Nonnull actions, ProcessRef _Nonnull parent, size_t* _Nonnull pOutFailedActionIndex)
{
    decl_try_err();

    *pOutFailedActionIndex = 0;

    if (actions->version < _SPAWN_ACTIONS_VERSION) {
        return EINVAL;
    }
    // The actions live in user space memory. Read the count once so that another
    // vcpu of the parent can't change it after we've checked it
    const size_t count = actions->count;
    if (count > _SPAWN_ACTIONS_MAX) {
        return ERANGE;
    }


    mtx_lock(&self->mtx);

    for (size_t i = 0; i < count; i++) {
        const _proc_spawn_action_t* act = &actions->action[i];

        switch (act->type) {
            case _SPAWN_AT_SETCWD:
                err = FileManager_SetWorkingDirectoryPath(&self->fm, act->u.path);
                break;

            case _SPAWN_AT_SETROOTDIR:
                err = FileManager_SetRootDirectoryPath(&self->fm, act->u.path);
                break;

            case _SPAWN_AT_PASSFD:
            case _SPAWN_AT_SHAREFD:
                err = HandlerTable_DupHandlerTo(&parent->HandlerTable, act->u.fd_map.fd, &self->HandlerTable, act->u.fd_map.to_fd);
                break;

            default:
                err = EINVAL;
                break;
        }

        if (err != EOK) {
            *pOutFailedActionIndex = i;
            break;
        }
    }

    mtx_unlock(&self->mtx);

    return err;
}
