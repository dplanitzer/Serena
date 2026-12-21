// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <__stdlib.h>

char * _Nullable * _Nonnull  environ;


void __env_init(char ** initial_envp)
{
    environ = initial_envp;
}
