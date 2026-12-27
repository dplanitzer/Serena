// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "TerminalControllerHandler.h"
#include <ext/limits.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <filesystem/Filesystem.h>
#include <filesystem/Inode.h>
#include <terminal/termfs.h>


errno_t TerminalControllerHandler_Create(fs_perms_t perms, uid_t uid, gid_t gid, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    TerminalRef term = NULL;
    InodeRef node = NULL;
    TerminalControllerHandlerRef self;

    *pOutHandler = NULL;

    err = termfs_create_terminal(perms, uid, gid, &term, &node);
    if (err != EOK) {
        return err;
    }

    // A controller has to handle the input and the output
    err = PseudoHandler_Create(class(TerminalControllerHandler), FD_TYPE_DEVICE, node, O_RDWR | O_USERSPACE, (HandlerRef*)&self);
    if (err == EOK) {
        self->term = term;
        *pOutHandler = (HandlerRef)self;
    }
    else {
        termfs_remove_terminal(term);
        Object_Release(term);
    }
    Inode_Relinquish(node);

    return err;
}

void TerminalControllerHandler_deinit(TerminalControllerHandlerRef _Nonnull self)
{
    if (self->term) {
        termfs_remove_terminal(self->term);
        Object_Release(self->term);
        self->term = NULL;
    }
}

errno_t TerminalControllerHandler_read(TerminalControllerHandlerRef _Nonnull self, fd_flags_t slotFlags, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    const bool isNonBlocking = (slotFlags & O_NONBLOCK) == O_NONBLOCK;

    return Terminal_ReadOutput(self->term, buf, nBytesToRead, (isNonBlocking) ? &NANOTIME_ZERO : &NANOTIME_INF, nOutBytesRead);
}

errno_t TerminalControllerHandler_write(TerminalControllerHandlerRef _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    Terminal_WriteInput(self->term, buf, nBytesToWrite);
    *nOutBytesWritten = nBytesToWrite;

    return EOK;
}

errno_t TerminalControllerHandler_control(TerminalControllerHandlerRef _Nonnull self, int cmd, va_list ap)
{
    switch (cmd) {
        case IOCMD_TTY_NUMBER: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            int* pnum = va_arg(ap, int*);

            if (pnum == NULL) {
                return EINVAL;
            }
            *pnum = Terminal_GetNumber(self->term);
            return EOK;
        }

        case IOCMD_TTY_READ_OUTPUT: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const nanotime_t* deadline = va_arg(ap, const nanotime_t*);
            void* buf = va_arg(ap, void*);
            const size_t nbytes = va_arg(ap, size_t);
            ssize_t* pnread = va_arg(ap, ssize_t*);

            if (deadline == NULL || buf == NULL || pnread == NULL) {
                return EINVAL;
            }
            return Terminal_ReadOutput(self->term, buf, __min(nbytes, (size_t)SSIZE_MAX), deadline, pnread);
        }

        case IOCMD_TTY_BOUNDS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            tty_bounds_t* scr = va_arg(ap, tty_bounds_t*);

            if (scr == NULL) {
                return EINVAL;
            }
            Terminal_GetScreenSize(self->term, scr);
            return EOK;
        }

        case IOCMD_TTY_SET_BOUNDS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const tty_bounds_t* scr = va_arg(ap, const tty_bounds_t*);

            if (scr == NULL) {
                return EINVAL;
            }
            return Terminal_SetScreenSize(self->term, scr);
        }

        default:
            return Handler_Super_Control(TerminalControllerHandler, cmd, ap);
    }
}

errno_t TerminalControllerHandler_getEventSource(TerminalControllerHandlerRef _Nonnull self, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource)
{
    return Terminal_GetEventSource(self->term, kTerminalEnd_Controller, chg, pOutSource);
}

bool TerminalControllerHandler_queryEvents(TerminalControllerHandlerRef _Nonnull self, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    return Terminal_QueryEvents(self->term, kTerminalEnd_Controller, reg, evt);
}


class_func_defs(TerminalControllerHandler, PseudoHandler,
override_func_def(deinit, TerminalControllerHandler, Object)
override_func_def(read, TerminalControllerHandler, Handler)
override_func_def(write, TerminalControllerHandler, Handler)
override_func_def(control, TerminalControllerHandler, Handler)
override_func_def(getEventSource, TerminalControllerHandler, Handler)
override_func_def(queryEvents, TerminalControllerHandler, Handler)
);
