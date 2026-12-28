// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/proc_event.h>
#include <serena/_syscall.h>

int proc_sendevent(int target, pid_t id, int event)
{
    return (int)_syscall3(SC_proc_sendevent, target, id, event);
}
