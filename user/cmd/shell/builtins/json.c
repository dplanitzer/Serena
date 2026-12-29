// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"


typedef struct args {
    const Value* value;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("json <value>"),

    ARG_REQUIRED_POSITIONAL_VALUE(value, "expected a value")
);


// Returns the JSON text of the value. This is the way to pass an array to a command as a
// single argument.
int cmd_json(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (Frame_ParseArgs(vm, f, params, &args)) {
        Value json;

        Value_InitJSON(&json, args.value);
        Frame_SetResult(f, &json);
        Value_Deinit(&json);
    }

    return 0;
}
