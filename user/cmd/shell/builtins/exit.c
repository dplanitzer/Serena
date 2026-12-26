// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Interpreter.h"
#include "Utilities.h"
#include <stdio.h>
#include <stdlib.h>



int cmd_exit(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    // Leaving the login shell ends the session of the user
    if (!ip->isLoginShell || !ip->isInteractive || confirm_prompt("Are you sure you want to logout?")) {
        exit((argc > 1) ? atoi(argv[1]) : EXIT_SUCCESS);
        /* NOT REACHED */
    }
    OpStack_PushVoid(ip->opStack);

    return EXIT_SUCCESS;
}
