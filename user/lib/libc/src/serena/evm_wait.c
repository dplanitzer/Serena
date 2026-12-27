// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/evm.h>

int evm_wait(int fd, evm_event_t* _Nonnull events, size_t max_events, sigset_t sigs, sigset_t* _Nullable out_sigs, int flags, const nanotime_t* _Nullable wtp)
{
    size_t count;

    return (_syscall(SC_evm_wait, fd, events, max_events, sigs, out_sigs, flags, wtp, &count) == 0) ? (int)count : -1;
}
