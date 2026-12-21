// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdlib.h>
#include <serena/process.h>

_Noreturn void _Exit(int status)
{
    proc_exit(status);
}
