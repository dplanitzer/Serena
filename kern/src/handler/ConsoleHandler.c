// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "ConsoleHandler.h"
#include <console/Console.h>


errno_t ConsoleHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    return PseudoHandler_Create(class(ConsoleHandler), FD_TYPE_DEVICE, ip, flags, pOutHandler);
}

errno_t ConsoleHandler_write(struct ConsoleHandler* _Nonnull self, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    if ((Handler_GetFlags(self) & O_WRONLY) == 0) {
        return EBADF;
    }

    Console_Write(pBuffer, nBytesToWrite);
    *nOutBytesWritten = nBytesToWrite;
    return EOK;
}


class_func_defs(ConsoleHandler, PseudoHandler,
override_func_def(write, ConsoleHandler, Handler)
);
