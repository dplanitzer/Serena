//
//  shutdown.c
//  sh
//
//  Created by Dietmar Planitzer on 4/22/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "Interpreter.h"
#include "Utilities.h"
#include <stdio.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/filesystem.h>
#include <clap.h>
#include <flowterm.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("shutdown")
);


// Flushes all file system data to disk and then halts the shell forever
static void do_shutdown(void)
{
    fs_sync();
    
    fputs("It is now safe to turn power to your computer off.\n", stdout);
    ft_cursor(FT_OFF);
    ft_flush();

    for (;;) {
        (void)clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
    }
}

int cmd_shutdown(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        do_shutdown();
        // NOT REACHED
    }
    else {
        exitCode = clap_exit_code(status);
    }
    OpStack_PushVoid(ip->opStack);

    return exitCode;
}
