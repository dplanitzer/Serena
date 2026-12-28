// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef __SERENA_SYSCALL_H
#define __SERENA_SYSCALL_H 1

#include <kpi/syscall.h>

__CPP_BEGIN

// Invokes the system call 'scno' with the given arguments and returns the
// system call result. The result is >= 0 if the system call was successful.
// Otherwise it is -1 and errno is set.
// Use of this function is discouraged. Applications should use the corresponding
// library functions instead and only fall back to this function if there is no
// other way to do what they need.
extern intptr_t _syscall(int scno, ...);

// Same as _syscall() but returns the result of the system call as is and never
// sets errno. This is only meant for system calls that can not fail and that may
// return any value, like SC_vcpu_getdata.
extern intptr_t _syscall_raw(int scno, ...);

__CPP_END

#endif /* __SERENA_SYSCALL_H */
