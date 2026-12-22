// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef _KERNELD_H_
#define _KERNELD_H_

#include <process/Process.h>

// Path of the first user space process
#define SYSTEMD_PATH    "/System/Commands/systemd"

extern ProcessRef _Nonnull  gKernelProcess;


// Initializes the kerneld process and adopts the calling vcpu as kerneld's main
// vcpu.
extern errno_t kerneld_init(void);

// Spawns systemd from the kernel process context.
extern errno_t kerneld_spawn_systemd(ProcessRef _Nonnull self, FileHierarchyRef _Nonnull fh);

#endif /* _KERNELD_H_ */
