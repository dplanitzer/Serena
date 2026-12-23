// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/fd.h>
#include <serena/process.h>
#include <__readdir.h>


int proc_exec(dir_t _Nullable wd, const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[])
{
    // The kernel closes all descriptors without O_PERSISTEXEC on exec. Keep
    // stdin, stdout and stderr so that the new image inherits them. Note that
    // a descriptor that isn't open is simply skipped (fd_setflags() fails with
    // EBADF). O_PERSISTEXEC is a property of the descriptor and thus doesn't
    // affect other descriptors that share the I/O channel.
    for (int fd = 0; fd <= 2; fd++) {
        (void)fd_setflags(fd, FD_FOP_ADD, O_PERSISTEXEC);
    }

    return (int)_syscall(SC_proc_exec, (wd) ? _dir_fd(wd) : FD_CWD, path, argv, envp);
}
