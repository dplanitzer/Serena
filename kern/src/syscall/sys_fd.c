// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "syscalldecls.h"
#include <handler/InodeHandler.h>
#include <handler/HandlerTable.h>
#include <kern/kernlib.h>
#include <process/ProcessPriv.h>


SYSCALL_1(fd_close, int fd)
{
    ProcessRef pp = vp->proc;

    return HandlerTable_CloseHandler(&pp->HandlerTable, pa->fd);
}

SYSCALL_3(fd_read, int fd, void* _Nonnull buffer, size_t nBytesToRead)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;
    fd_flags_t slotFlags;
    ssize_t nBytesRead = 0;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, &slotFlags)) == EOK) {
        err = Handler_Read(hnd, slotFlags, pa->buffer, __SSizeByClampingSize(pa->nBytesToRead), &nBytesRead);
        Object_Release(hnd);
    }
    return syscall_result(err, nBytesRead);
}

SYSCALL_3(fd_write, int fd, const void* _Nonnull buffer, size_t nBytesToWrite)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;
    fd_flags_t slotFlags;
    ssize_t nBytesWritten = 0;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, &slotFlags)) == EOK) {
        err = Handler_Write(hnd, slotFlags, pa->buffer, __SSizeByClampingSize(pa->nBytesToWrite), &nBytesWritten);
        Object_Release(hnd);
    }
    return syscall_result(err, nBytesWritten);
}

SYSCALL_4(fd_seek, int fd, off_t offset, off_t* _Nullable pOutNewPos, int whence)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        err = Handler_Seek(hnd, pa->offset, pa->pOutNewPos, pa->whence);
        Object_Release(hnd);
    }
    return err;
}

SYSCALL_1(fd_type, int fd)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;
    int type = 0;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        type = Handler_GetType(hnd);
        Object_Release(hnd);
    }
    return syscall_result(err, type);
}

SYSCALL_3(fd_setflags, int fd, int op, fd_flags_t flags)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    fd_flags_t old_flags = 0;

    // O_NONBLOCK and O_PERSISTEXEC are applied to the descriptor and the other
    // modifiable flags to the handler
    err = HandlerTable_SetFlags(&pp->HandlerTable, pa->fd, pa->op, pa->flags & O_USERMASK, &old_flags);
    return syscall_result(err, old_flags & O_USERMASK);
}

// The number of arguments depends on the command. We always get the maximum number
// of words and the handler picks up what it needs
SYSCALL_3(fd_cntl, int fd, int cmd, intptr_t args[SYSCALL_MAX_ARG_WORDS - 2])
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;
    int result = 0;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        err = Handler_Control(hnd, pa->cmd, (va_list)pa->args, &result);
        Object_Release(hnd);
    }
    return syscall_result(err, result);
}

SYSCALL_2(fd_truncate, int fd, off_t length)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        err = Handler_Truncate(hnd, pa->length);
        Object_Release(hnd);
    }
    return err;
}

SYSCALL_3(fd_preallocate, int fd, off_t size, int flags)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        err = Handler_Preallocate(hnd, pa->size, pa->flags);
        Object_Release(hnd);
    }
    return err;
}

SYSCALL_2(fd_attr, int fd, fs_attr_t* _Nonnull attr)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        err = Handler_GetAttributes(hnd, pa->attr);
        Object_Release(hnd);
    }
    return err;
}

SYSCALL_2(fd_dup, int fd, int min_fd)
{
    ProcessRef pp = vp->proc;
    int new_fd;
    const errno_t err = HandlerTable_DupHandler(&pp->HandlerTable, pa->fd, pa->min_fd, &new_fd);

    return syscall_result(err, new_fd);
}

SYSCALL_2(fd_dup_to, int fd, int target_fd)
{
    ProcessRef pp = vp->proc;
    const errno_t err = HandlerTable_DupHandlerTo(&pp->HandlerTable, pa->fd, &pp->HandlerTable, pa->target_fd);

    return syscall_result(err, pa->target_fd);
}
