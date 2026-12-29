// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include "Foreground.h"
#include "Utilities.h"
#include <flowterm.h>
#include <readline.h>


typedef struct args {
    const char* prompt;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("input [prompt]"),

    ARG_POSITIONAL_STRING(prompt)
);


static void do_input(VM* _Nonnull vm, Frame* _Nonnull f, const char* _Nonnull prompt)
{
    // XXX figure out what to do about the max length. I.e. should probably be controllable with an argument
    rl_create_info_t info;

    info.tag = RL_CREATE_STRUCT_TAG;
    info.flags = RL_FLAG_EOF_ALWAYS;
    info.x = 0;
    info.width = RL_SCREEN_WIDTH;
    info.max_history_count = 0;
    info.prompt = prompt;
    info.term = NULL;

    rl_t lineReader = rl_create(&info); 
    
    // Ctrl-C and Ctrl-D have to reach the line reader. A signal wouldn't wake it up
    Foreground_Suspend();
    const char* line = rl_readline(lineReader);

    switch (rl_status(lineReader)) {
        case RL_STATUS_OK:
            Frame_SetCStringResult(f, line);
            break;

        case RL_STATUS_CANCELLED:
            Frame_SetCStringResult(f, line);
            Interrupt_Raise(&vm->interrupt);
            break;

        default:
            // Ctrl-D or there is no more input. Note that a non-interactive shell always
            // sees Ctrl-D as the end of the input. The result is Void
            break;
    }
    Foreground_Resume();
        
    if (vm->isInteractive) {
        ft_putc('\n');
    }

    rl_destroy(lineReader);
}

int cmd_input(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {""};

    if (Frame_ParseArgs(vm, f, params, &args) && Frame_CheckForeground(f, vm)) {
        do_input(vm, f, args.prompt);
    }

    return 0;
}
