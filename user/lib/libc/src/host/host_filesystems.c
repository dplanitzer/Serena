// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/host.h>
#include <serena/_syscall.h>


int host_filesystems(fsid_t* _Nonnull buf, size_t bufSize)
{
    return (int)_syscall2(SC_host_filesystems, buf, bufSize);
}
