//
//  pwd.c
//  sh
//
//  Created by Dietmar Planitzer on 1/11/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include "Interpreter.h"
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


// Pushes the current working directory on the op-stack. Pushes nothing and
// returns false if the directory can not be retrieved.
static bool do_pwd(InterpreterRef _Nonnull ip, const char* _Nonnull proc_name)
{
    char* buf = malloc(PATH_MAX);
    const bool ok = (proc_cwd(buf, PATH_MAX) == 0) ? true : false;

    if (ok) {
        OpStack_PushCString(ip->opStack, buf);
    }
    else {
        print_error(proc_name, NULL, errno);
    }
    free(buf);

    return ok;
}

int cmd_pwd(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        if (!do_pwd(ip, argv[0])) {
            exitCode = EXIT_FAILURE;
            OpStack_PushVoid(ip->opStack);
        }
    }
    else {
        exitCode = clap_exit_code(status);
        OpStack_PushVoid(ip->opStack);
    }

    return exitCode;
}
