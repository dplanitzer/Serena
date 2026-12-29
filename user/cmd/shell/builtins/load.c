// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>


typedef struct args {
    const char* path;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("load <path>"),

    ARG_REQUIRED_POSITIONAL_STRING(path, "expected a file path")
);


int cmd_load(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    char* text = NULL;
    size_t len = 0;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    if (read_contents_of_file(args.path, &text, &len) == 0) {
        Frame_SetStringResult(f, text, len);
        free(text);
    }
    else {
        print_error(f->name, args.path, errno);
        f->status = EXIT_FAILURE;
    }

    return 0;
}
