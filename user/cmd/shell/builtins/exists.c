// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include <serena/file.h>


typedef struct args {
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("exists <path>"),

    ARG_REQUIRED_POSITIONAL_STRING(path, "expected a path")
);


int cmd_exists(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (Frame_ParseArgs(vm, f, params, &args)) {
        Frame_SetBoolResult(f, (fs_access(vm->wd, args.path, F_OK) == 0) ? true : false);
    }

    return 0;
}
