// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/signal.h>

int sig_wait(sigset_t set, int flags, const nanotime_t* _Nullable wtp, sigset_t* _Nonnull out_sigs)
{
    return (int)_syscall(SC_sig_wait, set, flags, wtp, out_sigs);
}
