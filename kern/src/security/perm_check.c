// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "perm_check.h"
#include <filesystem/Filesystem.h>
#include <filesystem/Inode.h>
#include <kpi/fs_perms.h>
#ifndef __DISKIMAGE__
#include <kpi/process.h>
#endif

errno_t perm_check_node_access(InodeRef _Nonnull _Locked pNode, uid_t uid, gid_t gid, int mode)
{
    const fs_perms_t fsperms = Inode_GetPermissions(pNode);
    fs_perms_t reqPerms = 0;

    // Return EROFS if write permissions are requested but the disk is read-only.
    // This applies to everyone, including root.
    if ((mode & W_OK) == W_OK && Filesystem_IsReadOnly(Inode_GetFilesystem(pNode))) {
        return EROFS;
    }

    // Root may do anything with one exception: executing a file requires that
    // at least one execute permission bit is set (POSIX). Search permission for
    // a directory is always granted.
    // XXX probably temporary until we're getting around to designing a full permission model
    if (uid == UID_ROOT) {
        if ((mode & X_OK) == X_OK && !Inode_IsDirectory(pNode) && (fsperms & FS_ANY_X) == 0) {
            return EACCESS;
        }
        return EOK;
    }
    // XXX
    
    if ((mode & R_OK) == R_OK) {
        reqPerms |= FS_PRM_R;
    }
    if ((mode & W_OK) == W_OK) {
        reqPerms |= FS_PRM_W;
    }
    if ((mode & X_OK) == X_OK) {
        reqPerms |= FS_PRM_X;
    }


    fs_perms_t finalPerms;

    if (Inode_GetUserId(pNode) == uid) {
        finalPerms = fs_perms_get(fsperms, FS_CLS_USR);
    }
    else if (Inode_GetGroupId(pNode) == gid) {
        finalPerms = fs_perms_get(fsperms, FS_CLS_GRP);
    }
    else {
        finalPerms = fs_perms_get(fsperms, FS_CLS_OTH);
    }


    if ((finalPerms & reqPerms) == reqPerms) {
        return EOK;
    }
    else {
        return EACCESS;
    }
}

errno_t perm_check_node_attr_update(InodeRef _Nonnull _Locked pNode, uid_t uid)
{
    // Return EROFS if disk is read-only. This applies to everyone, including
    // root.
    if (Filesystem_IsReadOnly(Inode_GetFilesystem(pNode))) {
        return EROFS;
    }

    // XXX probably temporary until we're getting around to designing a full permission model
    if (uid == UID_ROOT) {
        return EOK;
    }
    // XXX

    return (Inode_GetUserId(pNode) == uid) ? EOK : EPERM;
}

#ifndef __DISKIMAGE__
errno_t perm_check_proc_control(uid_t uid, pid_t rcv_pid, uid_t rcv_uid)
{
    if (rcv_pid == PID_KERNELD) {
        // nobody may control kerneld
        return EPERM;
    }

    // XXX probably temporary until we're getting around to designing a full permission model
    if (uid == UID_ROOT) {
        return EOK;
    }
    // XXX

    return (uid == rcv_uid) ? EOK : EPERM;
}

errno_t perm_check_proc_set_owner(uid_t uid)
{
    // XXX probably temporary until we're getting around to designing a full permission model
    return (uid == UID_ROOT) ? EOK : EPERM;
}

errno_t perm_check_host_shutdown(pid_t pid)
{
    // XXX probably temporary until we're getting around to designing a full permission model
    // Only the system systemd may do this. It ends all user sessions and syncs the disks
    // first. Everyone else has to ask it to shut down the machine
    return (pid == PID_SYSTEMD) ? EOK : EPERM;
}
#endif
