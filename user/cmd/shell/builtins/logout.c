// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Interpreter.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <serena/proc_event.h>
#include <clap.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("logout")
);


// Ends the session of the user. Only returns if this fails.
static int do_logout(InterpreterRef _Nonnull ip, const char* _Nonnull proc_name)
{
    if (ip->isLoginShell) {
        // The session ends when the login shell exits
        exit(EXIT_SUCCESS);
        /* NOT REACHED */
    }

    if (notify_session_leader(PROC_EVT_LOGOUT_REQUEST) == 0) {
        // Don't execute any more commands. We'll be terminated together with the session
        wait_forever();
        /* NOT REACHED */
    }

    print_error(proc_name, NULL, errno);
    return EXIT_FAILURE;
}

int cmd_logout(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        // A script can not answer the question
        if (!ip->isInteractive || confirm_prompt("Are you sure you want to logout?")) {
            exitCode = do_logout(ip, argv[0]);
        }
    }
    else {
        exitCode = clap_exit_code(status);
    }
    OpStack_PushVoid(ip->opStack);

    return exitCode;
}
