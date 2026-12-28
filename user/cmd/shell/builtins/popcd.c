// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <clap.h>
#include <errno.h>
#include <stdlib.h>
#include <ext/stdio.h>
#include <serena/process.h>



static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("popcd")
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
        fiprintf(stderr, "%s: empty stack\n", proc_name);
        return EXIT_FAILURE;
    }
}

int cmd_popcd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode;

    if (!clap_should_exit(status)) {
        exitCode = do_popcd(vm, argv[0]);
    }
    else {
        exitCode = clap_exit_code(status);
    }

    f->status = exitCode;
    return 0;
}
