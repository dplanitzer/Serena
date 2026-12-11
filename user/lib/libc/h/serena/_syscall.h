//
//  _syscall.h
//  libc
//
//  Created by Dietmar Planitzer on 12/10/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __SERENA_SYSCALL_H
#define __SERENA_SYSCALL_H 1

#include <kpi/syscall.h>

__CPP_BEGIN

// Invokes the system call 'scno' with the given arguments and returns the
// system call result. Use of this function is discouraged. Applications should
// use the corresponding library functions instead and only fall back to this
// function if there is no other way to do what they need.
extern intptr_t _syscall(int scno, ...);

__CPP_END

#endif /* __SERENA_SYSCALL_H */
