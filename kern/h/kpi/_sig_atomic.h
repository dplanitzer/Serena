// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef __KPI_SIG_ATOMIC_H
#define __KPI_SIG_ATOMIC_H 1

// An integer type that can be accessed as an atomic entity even in the presence
// of asynchronous interrupts. Declare variables of this type 'volatile'.
typedef int sig_atomic_t;

#endif /* __KPI_SIG_ATOMIC_H */
