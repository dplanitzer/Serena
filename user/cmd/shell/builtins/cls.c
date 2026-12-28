// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include <stdlib.h>
#include <clap.h>
#include <flowterm.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("cls"),
    CLAP_PROLOG("Clear the screen.")
);


int cmd_cls(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;
    
    if (!clap_should_exit(status)) {
        ft_cls();
        ft_flush();
    }
    else {
        exitCode = clap_exit_code(status);
    }    

    f->status = exitCode;
    return 0;
}
