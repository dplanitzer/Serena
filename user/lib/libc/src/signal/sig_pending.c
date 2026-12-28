// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/signal.h>

int sig_pending(sigset_t* _Nonnull set)
{
    return (int)_syscall1(SC_sig_pending, set);
}
