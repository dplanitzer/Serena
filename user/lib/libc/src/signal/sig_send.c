// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/signal.h>

int sig_send(int target, id_t id, int signo)
{
    return (int)_syscall3(SC_sig_send, target, id, signo);
}
