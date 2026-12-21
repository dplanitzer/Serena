// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/process.h>
#include <serena/signal.h>


int proc_terminate(pid_t pid)
{
    return sig_send(SIG_TARGET_PROC, pid, SIG_FORCE_QUIT);
}
