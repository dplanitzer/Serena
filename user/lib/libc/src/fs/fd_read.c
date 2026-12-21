// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>


ssize_t fd_read(int fd, void* _Nonnull buf, size_t nbytes)
{
    ssize_t nBytesRead;

    if (_syscall(SC_fd_read, fd, buf, nbytes, &nBytesRead) == 0) {
        return nBytesRead;
    }
    else {
        return -1;
    }
}
