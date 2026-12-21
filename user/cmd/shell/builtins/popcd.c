//
//  popcd.c
//  sh
//
//  Created by Dietmar Planitzer on 4/22/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "Interpreter.h"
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


static int do_popcd(InterpreterRef _Nonnull ip, const char* _Nonnull proc_name)
{
    if (ip->cdStackTos) {
        if (proc_setcwd(ip->cdStackTos->path) != 0) {
            // Leave the entry on the stack so that the user can try again
            print_error(proc_name, ip->cdStackTos->path, errno);
            return EXIT_FAILURE;
        }

        CDEntry* ep = ip->cdStackTos;

        ip->cdStackTos = ep->prev;
        free(ep->path);
        free(ep);

        return EXIT_SUCCESS;
    }
    else {
        fiprintf(stderr, "%s: empty stack\n", proc_name);
        return EXIT_FAILURE;
    }
}

int cmd_popcd(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode;

    if (!clap_should_exit(status)) {
        exitCode = do_popcd(ip, argv[0]);
    }
    else {
        exitCode = clap_exit_code(status);
    }

    OpStack_PushVoid(ip->opStack);
    return exitCode;
}
