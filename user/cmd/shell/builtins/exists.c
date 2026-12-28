// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include <clap.h>
#include <serena/file.h>


static const char* path;

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("exists <path>"),

    CLAP_REQUIRED_POSITIONAL_STRING(&path, "expected a path")
);


int cmd_exists(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);

    path = "";
    
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        Frame_SetBoolResult(f, (fs_access(NULL, path, F_OK) == 0) ? true : false);
    }
    else {
        exitCode = clap_exit_code(status);
    }
    
    f->status = exitCode;
    return 0;
}
