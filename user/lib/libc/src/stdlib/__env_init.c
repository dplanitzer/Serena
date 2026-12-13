//
//  __env_init.c
//  libc
//
//  Created by Dietmar Planitzer on 4/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <__stdlib.h>

char * _Nullable * _Nonnull  environ;


void __env_init(char ** initial_envp)
{
    environ = initial_envp;
}
