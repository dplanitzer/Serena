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

SYSCALL_4(fd_read, int fd, void* _Nonnull buffer, size_t nBytesToRead, ssize_t* _Nonnull nBytesRead)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;
    fd_flags_t slotFlags;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, &slotFlags)) == EOK) {
        err = Handler_Read(hnd, slotFlags, pa->buffer, __SSizeByClampingSize(pa->nBytesToRead), pa->nBytesRead);
        Object_Release(hnd);
    }
    return err;
}

SYSCALL_4(fd_write, int fd, const void* _Nonnull buffer, size_t nBytesToWrite, ssize_t* _Nonnull nBytesWritten)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;
    fd_flags_t slotFlags;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, &slotFlags)) == EOK) {
        err = Handler_Write(hnd, slotFlags, pa->buffer, __SSizeByClampingSize(pa->nBytesToWrite), pa->nBytesWritten);
        Object_Release(hnd);
    }
    return err;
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

SYSCALL_2(fd_type, int fd, int* _Nonnull pOutType)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        *(pa->pOutType) = Handler_GetType(hnd);
        Object_Release(hnd);
    }
    return err;
}

SYSCALL_4(fd_setflags, int fd, int op, fd_flags_t flags, fd_flags_t* _Nonnull pOldFlags)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    fd_flags_t old_flags;

    // O_NONBLOCK and O_PERSISTEXEC are applied to the descriptor and the other
    // modifiable flags to the handler
    err = HandlerTable_SetFlags(&pp->HandlerTable, pa->fd, pa->op, pa->flags & O_USERMASK, &old_flags);
    if (err == EOK) {
        *(pa->pOldFlags) = old_flags & O_USERMASK;
    }
    return err;
}

SYSCALL_3(fd_cntl, int fd, int cmd, va_list _Nullable ap)
{
    decl_try_err();
    ProcessRef pp = vp->proc;
    HandlerRef hnd;

    if ((err = HandlerTable_CopyHandler(&pp->HandlerTable, pa->fd, &hnd, NULL)) == EOK) {
        err = Handler_Control(hnd, pa->cmd, pa->ap);
        Object_Release(hnd);
    }
    return err;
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

SYSCALL_3(fd_dup, int fd, int min_fd, int* _Nonnull new_fd)
{
    ProcessRef pp = vp->proc;

    return HandlerTable_DupHandler(&pp->HandlerTable, pa->fd, pa->min_fd, pa->new_fd);
}

SYSCALL_3(fd_dup_to, int fd, int target_fd, int* _Nonnull new_fd)
{
    ProcessRef pp = vp->proc;
    const errno_t err = HandlerTable_DupHandlerTo(&pp->HandlerTable, pa->fd, &pp->HandlerTable, pa->target_fd);

    *(pa->new_fd) = (err == EOK) ? pa->target_fd : -1;
    return err;
}
