//
//  _syscall.h
//  kernel
//
//  Created by Dietmar Planitzer on 12/10/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __KERN_SYSCALL_H
#define __KERN_SYSCALL_H 1

#include <kpi/syscall.h>


// Invokes the system call 'scno' with the given arguments. This is used by
// kernel components which need to re-enter the kernel through the system call
// path (e.g. the Process class to relinquish a vcpu).
extern intptr_t _syscall(int scno, ...);

#endif /* __KERN_SYSCALL_H */
