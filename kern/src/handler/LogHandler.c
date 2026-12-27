// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "LogHandler.h"
#include <kern/log.h>


errno_t LogHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    return PseudoHandler_Create(class(LogHandler), FD_TYPE_DEVICE, ip, flags, pOutHandler);
}

errno_t LogHandler_read(struct LogHandler* _Nonnull self, fd_flags_t slotFlags, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    if ((Handler_GetFlags(self) & O_RDONLY) == 0) {
        return EBADF;
    }

    *nOutBytesRead = log_read(buf, nBytesToRead);
    return EOK;
}

errno_t LogHandler_write(struct LogHandler* _Nonnull self, fd_flags_t slotFlags, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    if ((Handler_GetFlags(self) & O_WRONLY) == 0) {
        return EBADF;
    }

    log_write(buf, nBytesToWrite);
    *nOutBytesWritten = nBytesToWrite;
    return EOK;
}


class_func_defs(LogHandler, PseudoHandler,
override_func_def(read, LogHandler, Handler)
override_func_def(write, LogHandler, Handler)
);
