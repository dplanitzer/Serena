//
//  proc_exec.c
//  libc
//
//  Created by Dietmar Planitzer on 5/15/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <serena/_syscall.h>
#include <serena/fd.h>
#include <serena/process.h>


int proc_exec(const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[])
{
    // The kernel closes all descriptors without O_PERSISTEXEC on exec. Keep
    // stdin, stdout and stderr so that the new image inherits them. Note that
    // a descriptor that isn't open is simply skipped (fd_setflags() fails with
    // EBADF) and that the flag is a property of the I/O channel and thus also
    // visible through descriptors in other processes that share the channel.
    for (int fd = 0; fd <= 2; fd++) {
        (void)fd_setflags(fd, FD_FOP_ADD, O_PERSISTEXEC);
    }

    return (int)_syscall(SC_proc_exec, path, argv, envp);
}
