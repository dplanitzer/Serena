// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <ext/stdio.h>
#include <serena/process.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("id")
);


int cmd_id(VM* _Nonnull vm, Frame* _Nonnull f)
{
    proc_user_info_t info;

    if (!Frame_ParseArgs(vm, f, params, NULL)) {
        return 0;
    }

    if (proc_info(PROC_SELF, PROC_INFO_USER, &info) == 0) {
        fiprintf(vm->out, "uid=%u, gid=%u\n", info.uid, info.gid);
    }
    else {
        print_error(f->name, NULL, errno);
        f->status = EXIT_FAILURE;
    }

    return 0;
}
