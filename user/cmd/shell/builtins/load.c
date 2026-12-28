// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <errno.h>
#include <clap.h>
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const char* path;

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("load <path>"),

    CLAP_REQUIRED_POSITIONAL_STRING(&path, "expected a file path")
);


static int do_load(Frame* _Nonnull f, const char* _Nonnull path, const char* _Nonnull proc_name)
{
    char* text = NULL;
    size_t len = 0;
    
    if (read_contents_of_file(path, &text, &len) == 0) {
        Frame_SetStringResult(f, text, len);
        free(text);
        return EXIT_SUCCESS;
    }
    else {
        print_error(proc_name, path, errno);
        return EXIT_FAILURE;
    }
}

int cmd_load(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode;

    if (!clap_should_exit(status)) {
        exitCode = do_load(f, path, argv[0]);
    }
    else {
        exitCode = clap_exit_code(status);
    }

    f->status = exitCode;
    return 0;
}
