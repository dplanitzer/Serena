// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <serena/process.h>


typedef struct args {
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("cd <directory>"),

    ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path to a directory")
);


int cmd_cd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    if (vm->wd) {
        Frame_SetError(f, "can not change the directory in the background");
    }
    else if (proc_setcwd(args.path) != 0) {
        Frame_SetErrno(f, args.path, errno);
    }

    return 0;
}
