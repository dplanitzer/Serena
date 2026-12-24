// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "TerminalHandler.h"
#include <filesystem/Inode.h>
#include <process/Process.h>
#include <terminal/Terminal.h>


errno_t TerminalHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    TerminalRef term = (TerminalRef)Inode_GetResource(ip);
    TerminalHandlerRef self;

    if (Terminal_IsHungUp(term)) {
        return ENODEV;
    }

    err = PseudoHandler_Create(class(TerminalHandler), FD_TYPE_TERMINAL, ip, flags, (HandlerRef*)&self);
    if (err == EOK) {
        self->term = Object_Retain(term);
        *pOutHandler = (HandlerRef)self;
    }

    return err;
}

void TerminalHandler_deinit(TerminalHandlerRef _Nonnull self)
{
    Object_Release(self->term);
    self->term = NULL;
}

errno_t TerminalHandler_read(TerminalHandlerRef _Nonnull self, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    const fd_flags_t flags = Handler_GetFlags(self);

    if ((flags & O_RDONLY) == 0) {
        return EBADF;
    }

    return Terminal_Read(self->term, buf, nBytesToRead, (flags & O_NONBLOCK) == 0, nOutBytesRead);
}

errno_t TerminalHandler_write(TerminalHandlerRef _Nonnull self, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    const fd_flags_t flags = Handler_GetFlags(self);

    if ((flags & O_WRONLY) == 0) {
        return EBADF;
    }

    return Terminal_Write(self->term, buf, nBytesToWrite, (flags & O_NONBLOCK) == 0, nOutBytesWritten);
}

errno_t TerminalHandler_control(TerminalHandlerRef _Nonnull self, int cmd, va_list ap)
{
    switch (cmd) {
        case IOCMD_TTY_SCREEN: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            con_screen_t* scr = va_arg(ap, con_screen_t*);

            if (scr == NULL) {
                return EINVAL;
            }
            Terminal_GetScreenSize(self->term, scr);
            return EOK;
        }

        case IOCMD_TTY_FOREGROUND: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            pid_t* pgrp = va_arg(ap, pid_t*);

            if (pgrp == NULL) {
                return EINVAL;
            }
            *pgrp = Terminal_GetForegroundGroup(self->term);
            return EOK;
        }

        case IOCMD_TTY_SET_FOREGROUND: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const pid_t pgrp = va_arg(ap, pid_t);

            return Terminal_SetForegroundGroup(self->term, pgrp, Process_GetSessionId(Process_GetCurrent()));
        }

        default:
            return Handler_Super_Control(TerminalHandler, cmd, ap);
    }
}


class_func_defs(TerminalHandler, PseudoHandler,
override_func_def(deinit, TerminalHandler, Object)
override_func_def(read, TerminalHandler, Handler)
override_func_def(write, TerminalHandler, Handler)
override_func_def(control, TerminalHandler, Handler)
);
