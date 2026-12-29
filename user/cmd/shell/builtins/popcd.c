// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <serena/process.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("popcd")
);


static void do_popcd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (vm->wd) {
        Frame_SetError(f, "can not change the directory in the background");
        return;
    }

    if (vm->cdStackTos) {
        if (proc_setcwd(vm->cdStackTos->path) != 0) {
            // Leave the entry on the stack so that the user can try again
            Frame_SetErrno(f, vm->cdStackTos->path, errno);
            return;
        }

        CDEntry* ep = vm->cdStackTos;

        vm->cdStackTos = ep->prev;
        free(ep->path);
        free(ep);
    }
    else {
        Frame_SetError(f, "empty stack");
    }
}

int cmd_popcd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (Frame_ParseArgs(vm, f, params, NULL)) {
        do_popcd(vm, f);
    }

    return 0;
}
