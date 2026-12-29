// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Stream.h"

#define SYNTAX_ERROR    "expected an array or dictionary"


typedef struct args {
    const Value* value;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("count [array | dictionary]"),

    ARG_POSITIONAL_VALUE(value)
);


// Counts the elements without keeping them in memory.
static int count_elements(const Value* _Nonnull vp, Frame* _Nonnull f)
{
    ElementReader reader;
    Value element;
    int32_t count = 0;
    int err = ElementReader_Init(&reader, vp);

    if (err != 0) {
        return err;
    }

    for (;;) {
        err = ElementReader_Next(&reader, &element);
        if (err != 0 || element.type == kValue_Never) {
            break;
        }
        Value_Deinit(&element);
        count++;
    }
    ElementReader_Deinit(&reader);

    if (err == 0) {
        Frame_SetIntegerResult(f, count);
    }
    return err;
}

int cmd_count(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    const Value* vp = Frame_GetSource(f, args.value, SYNTAX_ERROR);
    if (vp == NULL) {
        return 0;
    }

    switch (vp->type) {
        case kValue_Array:
        case kValue_Dictionary:
            Frame_SetIntegerResult(f, (int32_t)Value_GetCount(vp));
            return 0;

        case kValue_Stream:
            return count_elements(vp, f);

        default:
            Frame_SetError(f, "%s", SYNTAX_ERROR);
            return 0;
    }
}
