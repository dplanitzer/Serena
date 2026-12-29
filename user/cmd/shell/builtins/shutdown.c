// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdio.h>
#include <serena/proc_event.h>
#include <flowterm.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("shutdown")
);


// Asks the leader of our session to shut the system down. The system tells the user when
// it is safe to turn off power. Only returns if this fails.
static void do_shutdown(VM* _Nonnull vm, Frame* _Nonnull f)
{
    fputs("Shutting down...\n", vm->out);
    fflush(vm->out);
    ft_cursor(FT_OFF);
    ft_flush();

    if (notify_session_leader(PROC_EVT_SHUTDOWN_REQUEST) == 0) {
        wait_forever();
        /* NOT REACHED */
    }

    const int err = errno;
    ft_cursor(FT_ON);
    Frame_SetErrno(f, NULL, err);
}

int cmd_shutdown(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (!Frame_ParseArgs(vm, f, params, NULL) || !Frame_CheckForeground(f, vm)) {
        return 0;
    }

    // A script can not answer the question
    if (!vm->isInteractive || confirm_prompt(&vm->interrupt, "Are you sure you want to shut down the computer?")) {
        do_shutdown(vm, f);
    }

    return 0;
}
