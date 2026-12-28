// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <errno.h>
#include <stdio.h>
#include <serena/proc_event.h>
#include <clap.h>
#include <flowterm.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("shutdown")
);


// Asks the leader of our session to shut the system down. The system tells the user when
// it is safe to turn off power. Only returns if this fails.
static int do_shutdown(const char* _Nonnull proc_name)
{
    fputs("Shutting down...\n", stdout);
    ft_cursor(FT_OFF);
    ft_flush();

    if (notify_session_leader(PROC_EVT_SHUTDOWN_REQUEST) == 0) {
        wait_forever();
        /* NOT REACHED */
    }

    const int err = errno;
    ft_cursor(FT_ON);
    print_error(proc_name, NULL, err);
    return EXIT_FAILURE;
}

int cmd_shutdown(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        // A script can not answer the question
        if (!vm->isInteractive || confirm_prompt("Are you sure you want to shut down the computer?")) {
            exitCode = do_shutdown(argv[0]);
        }
    }
    else {
        exitCode = clap_exit_code(status);
    }

    f->status = exitCode;
    return 0;
}
