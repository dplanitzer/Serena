//
//  id.c
//  sh
//
//  Created by Dietmar Planitzer on 4/22/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "Interpreter.h"
#include "Utilities.h"
#include <errno.h>
#include <clap.h>
#include <stdlib.h>
#include <ext/stdio.h>
#include <serena/process.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("id")
);


int cmd_id(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    proc_user_info_t info;
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int r = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        if (proc_info(PROC_SELF, PROC_INFO_USER, &info) == 0) {
            iprintf("uid=%u, gid=%u\n", info.uid, info.gid);
        }
        else {
            print_error(argv[0], NULL, errno);
            r = EXIT_FAILURE;
        }
    }
    else {
        r = clap_exit_code(status);
    }

    OpStack_PushVoid(ip->opStack);
    return r;
}
