// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <ext/limits.h>
#include <filemanager/FilesystemManager.h>
#include <handler/HandlerTable.h>
#include <kpi/dir.h>
#include <kpi/disk.h>
#include <kpi/fd.h>
#include <kpi/filesystem.h>
#include <kpi/uid.h>
#include <process/ProcessPriv.h>


// The filesystem system calls work on a snapshot of the filesystem state of the
// process. They do not hold any process lock while they look up paths and do
// disk I/O. So they run independently of each other and of anyone who wants to
// look at the process or send it a signal.

SYSCALL_4(fs_open, int wd, const char* _Nonnull path, fd_flags_t oflags, int* _Nonnull pOutIoc)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    FSOperation fsop;
    HandlerRef hnd = NULL;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(pp, &fsop)) == EOK) {
        err = FSOperation_OpenFile(&fsop, pa->path, (pa->oflags & O_USERMASK) | O_USERSPACE, &hnd);
        FSOperation_Deinit(&fsop);
    }
    if (err == EOK) {
        err = HandlerTable_AdoptHandler(&pp->HandlerTable, hnd, pa->oflags, pa->pOutIoc);
    }

    if (err != EOK) {
        Object_Release(hnd);
        *(pa->pOutIoc) = -1;
    }
    return err;
}

SYSCALL_5(fs_create_file, int wd, const char* _Nonnull path, fd_flags_t oflags, fs_perms_t fsperms, int* _Nonnull pOutIoc)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    FSOperation fsop;
    HandlerRef hnd = NULL;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(pp, &fsop)) == EOK) {
        err = FSOperation_CreateFile(&fsop, pa->path, (pa->oflags & O_USERMASK) | O_USERSPACE, pa->fsperms, &hnd);
        FSOperation_Deinit(&fsop);
    }
    if (err == EOK) {
        err = HandlerTable_AdoptHandler(&pp->HandlerTable, hnd, pa->oflags, pa->pOutIoc);
    }

    if (err != EOK) {
        Object_Release(hnd);
        *(pa->pOutIoc) = -1;
    }
    return err;
}

SYSCALL_3(fs_open_directory, int wd, const char* _Nonnull path, int* _Nonnull pOutIoc)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    FSOperation fsop;
    HandlerRef hnd = NULL;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(pp, &fsop)) == EOK) {
        err = FSOperation_OpenDirectory(&fsop, pa->path, &hnd);
        FSOperation_Deinit(&fsop);
    }
    if (err == EOK) {
        err = HandlerTable_AdoptHandler(&pp->HandlerTable, hnd, 0, pa->pOutIoc);
    }

    if (err != EOK) {
        Object_Release(hnd);
        *(pa->pOutIoc) = -1;
    }
    return err;
}

SYSCALL_3(fs_create_directory, int wd, const char* _Nonnull path, fs_perms_t fsperms)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_CreateDirectory(&fsop, pa->path, pa->fsperms);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_attr, int wd, const char* _Nonnull path, fs_attr_t* _Nonnull attr)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_GetAttributes(&fsop, pa->path, pa->attr);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_truncate, int wd, const char* _Nonnull path, off_t length)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_TruncateFile(&fsop, pa->path, pa->length);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_access, int wd, const char* _Nonnull path, int mode)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_CheckAccess(&fsop, pa->path, pa->mode);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_unlink, int wd, const char* _Nonnull path, int mode)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_Unlink(&fsop, pa->path, pa->mode);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_4(fs_rename, int owd, const char* _Nonnull oldPath, int nwd,  const char* _Nonnull newPath)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->owd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }
    if (pa->nwd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_Rename(&fsop, pa->oldPath, pa->newPath);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_4(fs_setowner, int wd, const char* _Nonnull path, uid_t uid, gid_t gid)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_SetFileOwner(&fsop, pa->path, pa->uid, pa->gid);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_setperms, int wd, const char* _Nonnull path, fs_perms_t fsperms)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_SetFilePermissions(&fsop, pa->path, pa->fsperms);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_settimes, int wd, const char* _Nonnull path, const nanotime_t* _Nullable times)
{
    decl_try_err();
    FSOperation fsop;

    if (pa->wd != FD_CWD) {
        //XXX not yet
        return EINVAL;
    }

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_SetFileTimestamps(&fsop, pa->path, pa->times);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_3(fs_info, fsid_t fsid, int flavor, fs_info_ref _Nonnull info)
{
    decl_try_err();
    FilesystemRef fs = FilesystemManager_CopyFilesystemForId(gFilesystemManager, pa->fsid);

    if (fs) {
        err = Filesystem_GetInfo(fs, pa->flavor, pa->info);
        Object_Release(fs);
    }
    else {
        err = ENOFS;
    }

    return err;
}

SYSCALL_4(fs_property, fsid_t fsid, int flavor, char* _Nonnull buf, size_t bufSize)
{
    decl_try_err();
    FilesystemRef fs = FilesystemManager_CopyFilesystemForId(gFilesystemManager, pa->fsid);

    if (fs) {
        err = Filesystem_GetProperty(fs, pa->flavor, pa->buf, pa->bufSize);
        Object_Release(fs);
    }
    else {
        err = ENOFS;
    }

    return err;
}

SYSCALL_2(fs_setlabel, fsid_t fsid, const char* _Nonnull label)
{
    decl_try_err();

    // Renaming a volume affects every user of it. Only root may do it for now.
    // XXX revisit with the future permission model
    if (Process_GetUserId(vp->proc) != UID_ROOT) {
        return EPERM;
    }

    FilesystemRef fsp = FilesystemManager_CopyFilesystemForId(gFilesystemManager, pa->fsid);

    if (fsp) {
        err = Filesystem_SetLabel(fsp, pa->label);
        Object_Release(fsp);
    }
    else {
        err = ENOFS;
    }
    return err;
}

SYSCALL_4(fs_mount, const char* _Nonnull objectType, const char* _Nonnull objectName, const char* _Nonnull atDirPath, const char* _Nonnull params)
{
    decl_try_err();
    FSOperation fsop;

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_Mount(&fsop, pa->objectType, pa->objectName, pa->atDirPath, pa->params);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_2(fs_unmount, const char* _Nonnull atDirPath, int flags)
{
    decl_try_err();
    FSOperation fsop;

    if ((err = Process_CaptureFSOperationState(vp->proc, &fsop)) == EOK) {
        err = FSOperation_Unmount(&fsop, pa->atDirPath, pa->flags);
        FSOperation_Deinit(&fsop);
    }
    return err;
}

SYSCALL_0(fs_sync)
{
    FilesystemManager_Sync(gFilesystemManager);
    return EOK;
}
