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

errno_t TerminalHandler_read(TerminalHandlerRef _Nonnull self, fd_flags_t slotFlags, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    const fd_flags_t flags = Handler_GetFlags(self);

    if ((flags & O_RDONLY) == 0) {
        return EBADF;
    }

    return Terminal_Read(self->term, buf, nBytesToRead, (slotFlags & O_NONBLOCK) == 0, nOutBytesRead);
}

errno_t TerminalHandler_write(TerminalHandlerRef _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    const fd_flags_t flags = Handler_GetFlags(self);

    if ((flags & O_WRONLY) == 0) {
        return EBADF;
    }

    return Terminal_Write(self->term, buf, nBytesToWrite, (slotFlags & O_NONBLOCK) == 0, nOutBytesWritten);
}

errno_t TerminalHandler_control(TerminalHandlerRef _Nonnull self, int cmd, va_list ap)
{
    switch (cmd) {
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

        case IOCMD_TTY_DRAIN:
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            return Terminal_Drain(self->term);

        case IOCMD_TTY_DISCARD: {
            const fd_flags_t flags = Handler_GetFlags(self);
            const int mask = va_arg(ap, int);

            // Every direction needs its own access mode
            if (((mask & TTY_DISCARD_INPUT) != 0 && (flags & O_RDONLY) == 0)
                || ((mask & TTY_DISCARD_OUTPUT) != 0 && (flags & O_WRONLY) == 0)) {
                return EBADF;
            }

            return Terminal_Discard(self->term, mask);
        }

        case IOCMD_TTY_SET_HOTKEYS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const tty_hotkey_t* keys = va_arg(ap, const tty_hotkey_t*);
            const size_t nkeys = va_arg(ap, size_t);

            if (keys == NULL) {
                return EINVAL;
            }
            return Terminal_SetHotKeys(self->term, keys, nkeys);
        }

        case IOCMD_TTY_GET_HOTKEYS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            tty_hotkey_t* keys = va_arg(ap, tty_hotkey_t*);
            const size_t nkeys = va_arg(ap, size_t);

            if (keys == NULL) {
                return EINVAL;
            }
            return Terminal_GetHotKeys(self->term, keys, nkeys);
        }

        case IOCMD_TTY_ENABLE_HOTKEYS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int flag = va_arg(ap, int);

            Terminal_SetHotKeysEnabled(self->term, (flag != 0) ? true : false);
            return EOK;
        }

        case IOCMD_TTY_HOTKEYS_ENABLED: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            int* flag = va_arg(ap, int*);

            if (flag == NULL) {
                return EINVAL;
            }
            *flag = (Terminal_IsHotKeysEnabled(self->term)) ? 1 : 0;
            return EOK;
        }

        default:
            return Handler_Super_Control(TerminalHandler, cmd, ap);
    }
}

errno_t TerminalHandler_getEventSource(TerminalHandlerRef _Nonnull self, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource)
{
    return Terminal_GetEventSource(self->term, kTerminalEnd_Application, chg, pOutSource);
}

bool TerminalHandler_queryEvents(TerminalHandlerRef _Nonnull self, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    return Terminal_QueryEvents(self->term, kTerminalEnd_Application, reg, evt);
}


class_func_defs(TerminalHandler, PseudoHandler,
override_func_def(deinit, TerminalHandler, Object)
override_func_def(read, TerminalHandler, Handler)
override_func_def(write, TerminalHandler, Handler)
override_func_def(control, TerminalHandler, Handler)
override_func_def(getEventSource, TerminalHandler, Handler)
override_func_def(queryEvents, TerminalHandler, Handler)
);
