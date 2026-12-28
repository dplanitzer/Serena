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
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "Foreground.h"
#include "Utilities.h"
#include "Shell.h"

// The parser and the interpreter are recursive. The size of the stack determines how
// deep expressions and blocks may be nested.
#define SHELL_STACK_SIZE    (32 * 1024)

typedef struct main_args {
    int     argc;
    char**  argv;
} main_args_t;

static main_args_t gMainArgs;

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


static void shell_main(void* _Nullable arg)
{
    const int argc = ((const main_args_t*)arg)->argc;
    char** argv = ((const main_args_t*)arg)->argv;

    ft_init(0);

    clap_parse(0, params, argc, argv);
    const bool isInteractive = (arg_strings.count == 0) ? true : false;

    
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

// The stack of the main vcpu is too small for us and there is no way to ask for a
// bigger one. So the shell runs on a vcpu of its own.
int main(int argc, char *argv[])
{
    vcpu_attr_t attr;
    int qos, priority;

    _abort_on_nomem();

    gMainArgs.argc = argc;
    gMainArgs.argv = argv;

    vcpu_attr_init(&attr);
    if (vcpu_qos(vcpu_self(), &qos, &priority) == 0) {
        vcpu_attr_setqos(&attr, qos, priority);
    }
    attr.stack_size = SHELL_STACK_SIZE;

    const vcpu_t vp = vcpu_acquire(shell_main, &gMainArgs, &attr);
    vcpu_attr_destroy(&attr);
    if (vp == NULL) {
        print_error(argv[0], NULL, errno);
        return EXIT_FAILURE;
    }

    // This frees our stack. Do not return from here since this would exit the process
    vcpu_relinquish_self();
    /* NOT REACHED */
}
