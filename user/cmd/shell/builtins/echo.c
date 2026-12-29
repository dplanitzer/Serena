// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include <stdio.h>


typedef struct args {
    bool        isNoLine;
    bool        isNoSpace;
    arg_list_t  strs;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("echo [-n | --noline] [-s | --nospace] <strings ...>"),

    ARG_BOOL('n', "noline", isNoLine, "Do not output a newline"),
    ARG_BOOL('s', "nospace", isNoSpace, "Do not output a space between arguments"),
    ARG_VARARG(strs)
);


int cmd_echo(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    for (size_t i = 0; i < args.strs.count; i++) {
        if (i > 0 && !args.isNoSpace) {
            fputc(' ', vm->out);
        }
        Value_Write(&args.strs.values[i], vm->out);
    }

    if (!args.isNoLine) {
        fputc('\n', vm->out);
    }
    else {
        fflush(vm->out);
    }

    return 0;
}
