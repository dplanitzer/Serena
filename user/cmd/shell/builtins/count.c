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
    ARG_USAGE("count <array | dictionary>"),

    ARG_REQUIRED_POSITIONAL_VALUE(value, "expected an array or dictionary")
);


int cmd_count(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    if (args.value->type == kValue_Array || args.value->type == kValue_Dictionary) {
        Frame_SetIntegerResult(f, (int32_t)Value_GetCount(args.value));
    }
    else {
        Frame_SetError(f, "expected an array or dictionary");
    }

    return 0;
}
