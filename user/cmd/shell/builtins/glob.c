// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Errors.h"
#include "Glob.h"


typedef struct args {
    arg_list_t  patterns;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("glob <pattern ...>"),

    ARG_VARARG_STRINGS(patterns)
);


// Returns an array with the paths of the files that match the patterns.
int cmd_glob(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    GlobMatches matches;
    Value result;
    int err = 0;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }
    if (args.patterns.count == 0) {
        Frame_SetError(f, "expected a pattern");
        return 0;
    }

    GlobMatches_Init(&matches);
    for (size_t i = 0; i < args.patterns.count && err == 0; i++) {
        const char* pattern = Value_GetCharacters(&args.patterns.values[i]);

        err = Glob_Find(vm, pattern, &matches);
        if (err != 0 && err != EINTERRUPTED) {
            Frame_SetErrno(f, pattern, err);
        }
    }

    if (err == 0) {
        err = Value_InitArray(&result, matches.values, matches.count);
        if (err == 0) {
            Frame_SetResult(f, &result);
            Value_Deinit(&result);
        }
    }
    GlobMatches_Deinit(&matches);

    // The other errors are in the frame
    return (err == EINTERRUPTED) ? err : 0;
}
