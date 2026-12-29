// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <stdlib.h>


typedef struct args {
    int     exitCode;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("exit [exit_code]"),

    ARG_POSITIONAL_INT(exitCode)
);


int cmd_exit(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        if (f->status != EXIT_SUCCESS && !vm->isInteractive) {
            // A script that wants to exit should not go on just because the exit code
            // is wrong
            exit(EXIT_FAILURE);
            /* NOT REACHED */
        }
        return 0;
    }

    // Leaving the login shell ends the session of the user
    if (!vm->isLoginShell || !vm->isInteractive || confirm_prompt("Are you sure you want to logout?")) {
        exit(args.exitCode);
        /* NOT REACHED */
    }

    return 0;
}
