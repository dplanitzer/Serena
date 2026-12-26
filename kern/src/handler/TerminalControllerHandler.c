// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "TerminalControllerHandler.h"
#include <ext/limits.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <process/Process.h>
#include <terminal/termfs.h>


errno_t TerminalControllerHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    TerminalControllerHandlerRef self;

    // A controller has to handle the input and the output. This also makes sure
    // that e.g. 'type /tty/new' doesn't create a terminal.
    // Not EACCESS because this has nothing to do with the permissions of the caller
    if ((flags & O_RDWR) != O_RDWR) {
        return EINVAL;
    }

    err = PseudoHandler_Create(class(TerminalControllerHandler), FD_TYPE_DEVICE, ip, flags, (HandlerRef*)&self);
    if (err == EOK) {
        // The terminal belongs to the user who creates it
        ProcessRef pp = Process_GetCurrent();

        err = termfs_create_terminal(Process_GetUserId(pp), Process_GetGroupId(pp), &self->term);

        if (err == EOK) {
            *pOutHandler = (HandlerRef)self;
        }
        else {
            Object_Release(self);
        }
    }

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

errno_t TerminalControllerHandler_read(TerminalControllerHandlerRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    const bool isNonBlocking = (Handler_GetFlags(self) & O_NONBLOCK) == O_NONBLOCK;

    return Terminal_ReadOutput(self->term, buf, nBytesToRead, (isNonBlocking) ? &NANOTIME_ZERO : &NANOTIME_INF, nOutBytesRead);
}

errno_t TerminalControllerHandler_write(TerminalControllerHandlerRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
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


class_func_defs(TerminalControllerHandler, PseudoHandler,
override_func_def(deinit, TerminalControllerHandler, Object)
override_func_def(read, TerminalControllerHandler, Handler)
override_func_def(write, TerminalControllerHandler, Handler)
override_func_def(control, TerminalControllerHandler, Handler)
);
