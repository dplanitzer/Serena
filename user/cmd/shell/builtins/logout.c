// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <serena/proc_event.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("logout")
);


// Ends the session of the user. Only returns if this fails.
static int do_logout(VM* _Nonnull vm, const char* _Nonnull proc_name)
{
    if (vm->isLoginShell) {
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

int cmd_logout(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (!Frame_ParseArgs(vm, f, params, NULL)) {
        return 0;
    }

    // A script can not answer the question
    if (!vm->isInteractive || confirm_prompt("Are you sure you want to logout?")) {
        f->status = do_logout(vm, f->name);
    }

    return 0;
}
