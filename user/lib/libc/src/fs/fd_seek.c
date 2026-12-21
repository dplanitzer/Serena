// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>


off_t fd_seek(int fd, off_t offset, int whence)
{
    off_t newpos;
    
    if (_syscall(SC_fd_seek, fd, offset, &newpos, whence) == 0) {
        return newpos;
    }
    else {
        return -1ll;
    }
}
