// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <serena/_syscall.h>
#include <serena/process.h>


int proc_setowner(uid_t uid, gid_t gid)
{
    return (int)_syscall2(SC_proc_setowner, uid, gid);
}
