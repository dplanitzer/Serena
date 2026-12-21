// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/signal.h>

int sig_route(int op, int signo, int target, id_t id)
{
    return (int)_syscall(SC_sig_route, op, signo, target, id);
}
