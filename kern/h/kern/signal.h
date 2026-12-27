// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _KERN_SIGNAL_H
#define _KERN_SIGNAL_H 1

#include <kpi/signal.h>

// Privileged signals. Only the kernel is able to send them and user space doesn't get
// to see them. They only say how the vcpu should be woken up. The reason is stored in
// the state of the vcpu or its process.
//
// Use SIG_MAX to check a signal number that comes from user space and SIG_PRIV_MAX
// where privileged signals are allowed.
#define SIG_PRIV_MIN    24
#define SIG_PRIV_MAX    31

#define SIG_ABORT       31  // Aborts the ongoing system call. The vcpu then relinquishes itself or terminates the process
#define SIG_URGENT      30  // Some important system state has changed. The vcpu should enter the kernel and reevaluate its state now
#define SIG_CANCEL      29  // Reserved: will abort a single wait and leave the vcpu alive

#endif /* _KERN_SIGNAL_H */
