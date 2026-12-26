// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <clap.h>
#include <flowterm.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include "Foreground.h"
#include "Utilities.h"
#include "Shell.h"

static clap_string_array_t arg_strings = {NULL, 0};
static bool arg_isCommand = false;
static bool arg_isLogin = false;

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("shell [path ...]"),

    CLAP_BOOL('c', "command", &arg_isCommand, "tells the shell to interpret the provided string as a command"),
    CLAP_BOOL('l', "login", &arg_isLogin, "tells the shell that it is the login shell"),
    CLAP_VARARG(&arg_strings)
);


int main(int argc, char *argv[])
{
    _abort_on_nomem();

    ft_init(0);

    clap_parse(0, params, argc, argv);
    const bool isInteractive = (arg_strings.count == 0) ? true : false;

    
    // Enable SIG_CHILD reception
    sig_route(SIG_ROUTE_ADD, SIG_CHILD, SIG_TARGET_VCPU, VCPUID_MAIN);


    if (isInteractive) {
        Foreground_Init();
    }
    ShellRef sh = Shell_Create(isInteractive, arg_isLogin);
    bool hasError = false;

    if (isInteractive) {
        if (!arg_isLogin) {
            ft_fgcolor(&ft_ansi_cyan);
            ft_puts("\nSerena Shell v0.11.0-beta\n");
            ft_fgcolor(&ft_ansi_default);
            ft_puts("Copyright 2023 - 2026, Dietmar Planitzer.\n\n");
        }

        if (Shell_Run(sh) != 0) {
            print_error(argv[0], NULL, errno);
            hasError = true;
        }
    }
    else {
        // XXX arg_strings[1]... should be passed as arguments to the shell script/command
        // Note that the shell already reported the error to the user
        if (arg_isCommand) {
            hasError = (Shell_RunContentsOfString(sh, arg_strings.strings[0]) != 0) ? true : false;
        }
        else {
            hasError = (Shell_RunContentsOfFile(sh, arg_strings.strings[0]) != 0) ? true : false;
        }
    }
    Shell_Destroy(sh);
    ft_cleanup();

    exit((hasError) ? EXIT_FAILURE : EXIT_SUCCESS);
}
