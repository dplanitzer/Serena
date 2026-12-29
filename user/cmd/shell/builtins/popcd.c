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


static int do_popcd(VM* _Nonnull vm, const char* _Nonnull proc_name)
{
    if (vm->cdStackTos) {
        if (proc_setcwd(vm->cdStackTos->path) != 0) {
            // Leave the entry on the stack so that the user can try again
            print_error(proc_name, vm->cdStackTos->path, errno);
            return EXIT_FAILURE;
        }

        CDEntry* ep = vm->cdStackTos;

        vm->cdStackTos = ep->prev;
        free(ep->path);
        free(ep);

        return EXIT_SUCCESS;
    }
    else {
        command_error(proc_name, "empty stack");
        return EXIT_FAILURE;
    }
}

int cmd_popcd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (Frame_ParseArgs(vm, f, params, NULL)) {
        f->status = do_popcd(vm, f->name);
    }

    return 0;
}
