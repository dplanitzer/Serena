// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Foreground.h"
#include "VM.h"
#include "Utilities.h"
#include <readline.h>
#include <stdlib.h>
#include <clap.h>


static const char* prompt = "";

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("input [prompt]"),

    CLAP_POSITIONAL_STRING(&prompt)
);


static void do_input(VM* _Nonnull vm, Frame* _Nonnull f)
{
    // XXX figure out what to do about the max length. I.e. should probably be controllable with an argument
    rl_create_info_t info;

    info.tag = RL_CREATE_STRUCT_TAG;
    info.flags = RL_FLAG_EOF_ALWAYS;
    info.x = 0;
    info.width = RL_SCREEN_WIDTH;
    info.max_history_count = 0;
    info.prompt = prompt;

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
            Foreground_Interrupt();
            break;

        default:
            // Ctrl-D or there is no more input. Note that a non-interactive shell always
            // sees Ctrl-D as the end of the input. The result is Void
            break;
    }
    Foreground_Resume();
        
    if (vm->isInteractive) {
        putchar('\n');
    }

    rl_destroy(lineReader);
}

int cmd_input(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);

    prompt = "";

    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int exitCode = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        do_input(vm, f);
    }
    else {
        exitCode = clap_exit_code(status);
    }
    
    f->status = exitCode;
    return 0;
}
