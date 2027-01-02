// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "Handler.h"
#include <kpi/_seek.h>
#include <ext/ckdint.h>


errno_t Handler_Create(Class* _Nonnull pClass, int type, fd_flags_t oflags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    HandlerRef self;

    err = Object_Create(pClass, 0, (void**)&self);
    if (err == EOK) {
        // The descriptor flags (O_SLOTMASK) are stored in the handler table
        atomic_int_store(&self->flags, oflags & ~O_SLOTMASK);
        self->type = type;
        self->isPrivate = false;
    }
    *pOutHandler = self;
    
    return err;
}



errno_t Handler_SetFlags(HandlerRef _Nonnull self, int op, fd_flags_t flags, fd_flags_t* _Nullable pOldFlags)
{
    decl_try_err();
    const int hnd_modmask = O_MODMASK & ~O_SLOTMASK;
    const int mod_flags = flags & hnd_modmask;
    int old_flags;

    switch (op) {
        case _FD_FOP_NOP:
            old_flags = atomic_int_load(&self->flags);
            break;

        case FD_FOP_ADD:
            old_flags = atomic_int_fetch_or(&self->flags, mod_flags);
            break;

        case FD_FOP_REMOVE:
            old_flags = atomic_int_fetch_and(&self->flags, ~mod_flags);
            break;

        case FD_FOP_REPLACE:
            old_flags = atomic_int_load(&self->flags);
            
            for(;;) {
                const int new_flags = (old_flags & ~hnd_modmask) | mod_flags;

                if (atomic_int_compare_exchange_strong(&self->flags, &old_flags, new_flags)) {
                    break;
                }
            }
            break;

        default:
            old_flags = 0;
            err = EINVAL;
            break;
    }

    if (pOldFlags) {
        *pOldFlags = old_flags;
    }

    return err;
}


errno_t Handler_read(HandlerRef _Nonnull self, fd_flags_t slotFlags, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    return EINVAL;
}

errno_t Handler_write(HandlerRef _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    return EINVAL;
}


errno_t do_seek(off_t offset, int whence, off_t endPos, off_t* _Nonnull pos)
{
    if (whence == SEEK_SET) {
        if (offset >= 0ll) {
            *pos = offset;
        }
        else {
            return EINVAL;
        }
    }
    else if(whence == SEEK_CUR || whence == SEEK_END) {
        const off_t refPos = (whence == SEEK_END) ? endPos : *pos;
        off_t newPos;

        // off_t is a long long. The new position must be representable and
        // it must not be negative
        if (ckd_llong_add(&newPos, refPos, offset)) {
            return EOVERFLOW;
        }
        if (newPos < 0ll) {
            return EINVAL;
        }

        *pos = newPos;
    }
    else {
        return EINVAL;
    }

    return EOK;
}

errno_t Handler_seek(HandlerRef _Nonnull self, off_t offset, off_t* _Nullable pOutNewPos, int whence)
{
    return ESPIPE;
}

errno_t Handler_control(HandlerRef _Nonnull self, int cmd, va_list ap, int* _Nonnull pOutResult)
{
    return ENOTIOCTLCMD;
}

errno_t Handler_getAttributes(HandlerRef _Nonnull self, fs_attr_t* _Nonnull attr)
{
    return EINVAL;
}

errno_t Handler_truncate(HandlerRef _Nonnull self, off_t length)
{
    return EINVAL;
}

errno_t Handler_preallocate(HandlerRef _Nonnull self, off_t size, int flags)
{
    return EINVAL;
}

void Handler_shutdown(HandlerRef _Nonnull self)
{
}

errno_t Handler_getEventSource(HandlerRef _Nonnull self, struct evm_change* _Nonnull chg, struct EventSource* _Nullable * _Nonnull pOutSource)
{
    return EINVAL;
}

bool Handler_queryEvents(HandlerRef _Nonnull self, const struct EventRegistration* _Nonnull reg, struct evm_event* _Nonnull evt)
{
    return false;
}


class_func_defs(Handler, Object,
func_def(read, Handler)
func_def(write, Handler)
func_def(seek, Handler)
func_def(control, Handler)
func_def(getAttributes, Handler)
func_def(truncate, Handler)
func_def(preallocate, Handler)
func_def(shutdown, Handler)
func_def(getEventSource, Handler)
func_def(queryEvents, Handler)
);
