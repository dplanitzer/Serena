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

    if (Frame_ParseArgs(vm, f, params, &args) && proc_setcwd(args.path) != 0) {
        print_error(f->name, args.path, errno);
        f->status = EXIT_FAILURE;
    }

    return 0;
}
