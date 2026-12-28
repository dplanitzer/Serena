// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/pipe.h>


int pipe_create(int fds[2])
{
    return (int)_syscall1(SC_pipe_create, fds);
}
