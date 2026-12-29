// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Interpreter.h"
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

    if (!Frame_ParseArgs(vm, f, params, &args) || !Frame_CheckForeground(f, vm)) {
        return 0;
    }

    // Leaving the login shell ends the session of the user
    if (!vm->isLoginShell || !vm->isInteractive || confirm_prompt(&vm->interrupt, "Are you sure you want to logout?")) {
        Interpreter_StopBackground(vm->functionContext);
        exit(args.exitCode);
        /* NOT REACHED */
    }

    return 0;
}
