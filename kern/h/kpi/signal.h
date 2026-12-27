// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_SIGNAL_H
#define _KPI_SIGNAL_H 1

#include <stdint.h>
#include <kpi/_sig_atomic.h>

// A set of signals. Always 32 bits, no matter what the word size of the machine is
typedef uint32_t sigset_t;

// Number of signals that a signal set can hold
#define SIGSET_SIZE 32


// A signal wakes up a vcpu. It is a single bit in the set of pending signals of the
// vcpu. Sending a signal that is already pending has no effect. Signals can only be
// sent to a vcpu or to all members of a vcpu group.
//
// None of the signals has a meaning to the system. A bigger number means a higher
// priority. The numbers above SIG_MAX are reserved for the kernel.
#define SIG_MIN  0
#define SIG_MAX  23


#define sig_bit(__signo) (((sigset_t)1) << (__signo))


#define SIG_TARGET_VCPU         0   /* specific vcpu inside this process */
#define SIG_TARGET_VCPU_GROUP   1   /* all members of the vcpu group inside this process */

#endif /* _KPI_SIGNAL_H */
