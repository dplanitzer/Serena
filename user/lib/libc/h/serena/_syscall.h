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
// The number of arguments is limited to 7 words on 68k. A 64bit argument counts as
// two words.
extern intptr_t _syscall(int scno, ...);

// Faster versions of _syscall() for system calls with 0 to 3 arguments. Every argument
// must be 32bit or smaller. Use _syscall() if the system call has a 64bit argument.
#define _syscall0(__scno)                       __syscall1(__scno)
#define _syscall1(__scno, __a1)                 __syscall1(__scno, __a1)
#define _syscall2(__scno, __a1, __a2)           __syscall2(__scno, __a1, __a2)
#define _syscall3(__scno, __a1, __a2, __a3)     __syscall3(__scno, __a1, __a2, __a3)

// Do not use directly. Use the macros above because they check the number of arguments
extern intptr_t __syscall1(int scno, ...);
extern intptr_t __syscall2(int scno, ...);
extern intptr_t __syscall3(int scno, ...);

// Same as _syscall() but returns the result of the system call as is and never
// sets errno. This is only meant for system calls that can not fail, that have no
// arguments and that may return any value, like SC_vcpu_getdata.
extern intptr_t _syscall_raw(int scno);

__CPP_END

#endif /* __SERENA_SYSCALL_H */
