// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <stdio.h>
#include <stdlib.h>



int cmd_exit(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);

    // Leaving the login shell ends the session of the user
    if (!vm->isLoginShell || !vm->isInteractive || confirm_prompt("Are you sure you want to logout?")) {
        exit((argc > 1) ? atoi(argv[1]) : EXIT_SUCCESS);
        /* NOT REACHED */
    }

    f->status = EXIT_SUCCESS;
    return 0;
}
