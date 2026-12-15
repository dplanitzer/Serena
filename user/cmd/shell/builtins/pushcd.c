//
//  pushcd.c
//  sh
//
//  Created by Dietmar Planitzer on 4/22/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "Interpreter.h"
#include "Utilities.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <serena/file.h>
#include <serena/process.h>
#include <clap.h>

static const char* path;

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("pushcd <directory>"),

    CLAP_POSITIONAL_STRING(&path)
);


static int do_pushcd(InterpreterRef _Nonnull ip, const char* path, const char* proc_name)
{
    char* buf = malloc(PATH_MAX);
    
    if (proc_cwd(buf, PATH_MAX) != 0) {
        print_error(proc_name, NULL, errno);
        free(buf);
        return EXIT_FAILURE;
    }

    if (*path != '\0') {
        if (proc_setcwd(path) != 0) {
            print_error(proc_name, path, errno);
            free(buf);
            return EXIT_FAILURE;
        }
    }

    CDEntry* entry = calloc(1, sizeof(CDEntry));
    entry->path = strdup(buf);
    entry->prev = ip->cdStackTos;
    ip->cdStackTos = entry;

    free(buf);

    return EXIT_SUCCESS;
}

int cmd_pushcd(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    path = "";

    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode;

    if (!clap_should_exit(status)) {
        exitCode = do_pushcd(ip, path, argv[0]);
    }
    else {
        exitCode = clap_exit_code(status);
    }

    OpStack_PushVoid(ip->opStack);
    return exitCode;
}
