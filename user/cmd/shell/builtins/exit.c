// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Interpreter.h"
#include <stdio.h>
#include <stdlib.h>



int cmd_exit(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    exit((argc > 1) ? atoi(argv[1]) : EXIT_SUCCESS);
    /* NOT REACHED */
    return 0;
}
