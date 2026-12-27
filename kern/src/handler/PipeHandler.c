// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "PipeHandler.h"
#include <ipc/Pipe.h>


// PipeHandler does not need locking because:
// - it doesn't support seeking. Thus seeking state is constant
// - the pipe implementation protects read/write with a pipe lock anyway
 
errno_t PipeHandler_Create(PipeRef _Nonnull pipe, unsigned int mode, HandlerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    PipeHandlerRef self;

    if ((mode & O_RDWR) == 0 || (mode & O_RDWR) == O_RDWR) {
        return EACCESS;
    }

    err = Handler_Create(&kPipeHandlerClass, FD_TYPE_PIPE, mode, (HandlerRef*)&self);
    if (err == EOK) {
        self->pipe = Object_Retain(pipe);
        Pipe_Open(self->pipe, (mode & O_RDONLY) == O_RDONLY ? kPipeEnd_Read : kPipeEnd_Write);
    }

    *pOutSelf = (HandlerRef)self;
    return err;
}

void PipeHandler_deinit(PipeHandlerRef _Nonnull self)
{
    const fd_flags_t flags = Handler_GetFlags(self);
    const int pe = ((flags & O_RDONLY) == O_RDONLY) ? kPipeEnd_Read : kPipeEnd_Write;

    Pipe_Close(self->pipe, pe);
    Object_Release(self->pipe);
    self->pipe = NULL;
}

errno_t PipeHandler_read(PipeHandlerRef _Nonnull self, fd_flags_t slotFlags, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    const fd_flags_t flags = Handler_GetFlags(self);

    if ((flags & O_RDONLY) == 0) {
        return EBADF;
    }


    return Pipe_Read(self->pipe, pBuffer, nBytesToRead, (slotFlags & O_NONBLOCK) == 0, nOutBytesRead);
}

errno_t PipeHandler_write(PipeHandlerRef _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    const fd_flags_t flags = Handler_GetFlags(self);
    
    if ((flags & O_WRONLY) == 0) {
        return EBADF;
    }


    return Pipe_Write(self->pipe, pBuffer, nBytesToWrite, (slotFlags & O_NONBLOCK) == 0, nOutBytesWritten);
}

#define _pipe_end(__self) \
(((Handler_GetFlags(__self) & O_RDONLY) == O_RDONLY) ? kPipeEnd_Read : kPipeEnd_Write)

errno_t PipeHandler_getEventSource(PipeHandlerRef _Nonnull self, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource)
{
    return Pipe_GetEventSource(self->pipe, _pipe_end(self), chg, pOutSource);
}

bool PipeHandler_queryEvents(PipeHandlerRef _Nonnull self, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    return Pipe_QueryEvents(self->pipe, _pipe_end(self), reg, evt);
}


class_func_defs(PipeHandler, Handler,
override_func_def(deinit, PipeHandler, Object)
override_func_def(read, PipeHandler, Handler)
override_func_def(write, PipeHandler, Handler)
override_func_def(getEventSource, PipeHandler, Handler)
override_func_def(queryEvents, PipeHandler, Handler)
);
