// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <serena/process.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("pwd")
);


int cmd_pwd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (!Frame_ParseArgs(vm, f, params, NULL)) {
        return 0;
    }

    char* buf = malloc(PATH_MAX);

    if (proc_cwd(buf, PATH_MAX) == 0) {
        Frame_SetCStringResult(f, buf);
    }
    else {
        print_error(f->name, NULL, errno);
        f->status = EXIT_FAILURE;
    }
    free(buf);

    return 0;
}
