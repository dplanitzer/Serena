// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <serena/file.h>
#include <serena/process.h>
#include <clap.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("pwd")
);


// Returns the current working directory as the result of the command. Returns false if
// the directory can not be retrieved.
static bool do_pwd(Frame* _Nonnull f, const char* _Nonnull proc_name)
{
    char* buf = malloc(PATH_MAX);
    const bool ok = (proc_cwd(buf, PATH_MAX) == 0) ? true : false;

    if (ok) {
        Frame_SetCStringResult(f, buf);
    }
    else {
        print_error(proc_name, NULL, errno);
    }
    free(buf);

    return ok;
}

int cmd_pwd(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        if (!do_pwd(f, argv[0])) {
            exitCode = EXIT_FAILURE;
        }
    }
    else {
        exitCode = clap_exit_code(status);
    }

    f->status = exitCode;
    return 0;
}
