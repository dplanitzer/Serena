// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <flowterm.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "Args.h"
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

typedef struct args {
    bool        isCommand;
    bool        isLogin;
    arg_list_t  strs;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("shell [-l | --login] [path]"),
    ARG_USAGE("shell -c <command>"),

    ARG_BOOL('c', "command", isCommand, "tells the shell to interpret the provided string as a command"),
    ARG_BOOL('l', "login", isLogin, "tells the shell that it is the login shell"),
    ARG_VARARG(strs)
);

typedef struct options {
    char* _Nullable script;         // Path or command. NULL if the shell is interactive
    bool            isCommand;
    bool            isLogin;
} options_t;


// Parses the command line of the shell the same way the arguments of a builtin command
// are parsed: every argument is a word on the value stack. Returns false if the shell
// should exit with the exit code 'pOutStatus'.
static bool parse_command_line(VM* _Nonnull vm, int argc, char** _Nonnull argv, options_t* _Nonnull opts, int* _Nonnull pOutStatus)
{
    args_t args = {0};
    Frame f = {0};
    bool ok;

    for (int i = 0; i < argc; i++) {
        const int err = OpStack_PushString(vm->opStack, argv[i], strlen(argv[i]));

        if (err != 0) {
            print_error(argv[0], NULL, err);
            *pOutStatus = EXIT_FAILURE;
            return false;
        }

        if (i > 0) {
            Value* vp = OpStack_GetTos(vm->opStack);

            Value_FromLiteral(vp);
            vp->flags |= kValueFlag_Word;
        }
    }

    f.name = argv[0];
    f.args = OpStack_GetNth(vm->opStack, argc - 1) + 1;
    f.argc = argc - 1;
    Value_InitVoid(&f.result);

    ok = Frame_ParseArgs(vm, &f, params, &args);
    if (ok) {
        // XXX args.strs.values[1]... should be passed as arguments to the shell script/command
        if (args.strs.count > 0) {
            Value_ToString(&args.strs.values[0]);
            opts->script = strdup(Value_GetCharacters(&args.strs.values[0]));
        }
        opts->isCommand = args.isCommand;
        opts->isLogin = args.isLogin;
    }

    if (f.message) {
        command_error(argv[0], "%s", f.message);
        free(f.message);
    }

    *pOutStatus = f.status;
    OpStack_PopAll(vm->opStack);

    return ok;
}

static void shell_main(void* _Nullable arg)
{
    const int argc = ((const main_args_t*)arg)->argc;
    char** argv = ((const main_args_t*)arg)->argv;
    options_t opts = {0};
    int status = EXIT_SUCCESS;

    ft_init(0);

    ShellRef sh = Shell_Create();

    if (parse_command_line(sh->vm, argc, argv, &opts, &status)) {
        sh->vm->isLoginShell = opts.isLogin;

        if (opts.script == NULL) {
            Foreground_Init(&sh->vm->interrupt);
            Shell_MakeInteractive(sh);

            if (!opts.isLogin) {
                ft_fgcolor(&ft_ansi_cyan);
                ft_puts("\nSerena Shell v0.11.0-beta\n");
                ft_fgcolor(&ft_ansi_default);
                ft_puts("Copyright 2023 - 2026, Dietmar Planitzer.\n\n");
            }

            if (Shell_Run(sh) != 0) {
                print_error(argv[0], NULL, errno);
                status = EXIT_FAILURE;
            }
        }
        else {
            // Note that the shell already reported the error to the user
            status = (opts.isCommand) ? Shell_RunContentsOfString(sh, opts.script) : Shell_RunContentsOfFile(sh, opts.script);
        }
    }

    free(opts.script);
    Shell_Destroy(sh);
    ft_cleanup();

    exit(status);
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
    vcpu_attr_setstacksize(&attr, SHELL_STACK_SIZE);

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
