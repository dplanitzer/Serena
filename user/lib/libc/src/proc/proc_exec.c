//
//  proc_exec.c
//  libc
//
//  Created by Dietmar Planitzer on 5/15/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <serena/_syscall.h>
#include <serena/process.h>


int proc_exec(const char* _Nonnull path, const char* _Nullable argv[], const char* _Nullable envp[])
{
    return (int)_syscall(SC_proc_exec, path, argv, envp);
}
