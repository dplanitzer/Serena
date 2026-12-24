// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Shell.h"
#include "Errors.h"
#include "Foreground.h"
#include "Utilities.h"
#include <assert.h>
#include <flowterm.h>
#include <stdbool.h>
#include <ext/stdio.h>
#include <stdlib.h>
#include <string.h>


ShellRef _Nonnull Shell_Create(bool isInteractive)
{
    ShellRef self = calloc(1, sizeof(Shell));

    if (isInteractive) {
        rl_create_info_t info;

        info.tag = RL_CREATE_STRUCT_TAG;
        info.flags = 0;
        info.x = 0;
        info.width = RL_SCREEN_WIDTH;
        info.max_history_count = 10;
        info.prompt = ">";

        self->lineReader = rl_create(&info);
    }
    self->parser = Parser_Create();
    self->interpreter = Interpreter_Create(self->lineReader);

    return self;
}

void Shell_Destroy(ShellRef _Nullable self)
{
    if (self) {
        Interpreter_Destroy(self->interpreter);
        self->interpreter = NULL;
        Parser_Destroy(self->parser);
        self->parser = NULL;
        rl_destroy(self->lineReader);
        self->lineReader = NULL;
        free(self);
    }
}

// Parses and executes 'str'. Errors are reported to the user. Returns the error
// that stopped the execution, or 0.
static int _Shell_ExecuteString(ShellRef _Nonnull self, const char* _Nonnull str, Script* _Nonnull script, bool isInteractive)
{
    int err = 0;
    const ExecuteOptions options = (isInteractive) ? kExecute_Interactive : kExecute_PushScope;

    Script_Reset(script);

    err = Parser_Parse(self->parser, str, script);
    if (err == 0) {
        err = Interpreter_Execute(self->interpreter, script, options);
    }

    if (err == EINTERRUPTED) {
        // The terminal has discarded the output that it hadn't shown yet. This may
        // have included changes to the cursor, colors, etc. The command may also
        // have been in the middle of a line
        ft_cleanup();
        putchar('\n');
    }
    else if (err != 0) {
        iprintf("Error: %s.\n", shell_strerror(err));
    }

    return err;
}

int Shell_Run(ShellRef _Nonnull self)
{
    if (self->lineReader == NULL) {
        errno = EINVAL;
        return -1;
    }

    Script* script = Script_Create();

    while (true) {
        const char* line = rl_readline(self->lineReader);

        putchar('\n');
        if (rl_status(self->lineReader) == RL_STATUS_EOF) {
            // The terminal is gone
            break;
        }

        Foreground_Begin();
        _Shell_ExecuteString(self, line, script, true);    // No script scope in interactive mode
        Foreground_End();
    }

    Script_Destroy(script);
    errno = EIO;
    return -1;
}

int Shell_RunContentsOfString(ShellRef _Nonnull self, const char* _Nonnull str)
{
    Script* script = Script_Create();
    const int err = _Shell_ExecuteString(self, str, script, false);

    Script_Destroy(script);
    return (err == 0) ? 0 : -1;
}

int Shell_RunContentsOfFile(ShellRef _Nonnull self, const char* _Nonnull path)
{
    char* text = NULL;

    if (read_contents_of_file(path, &text, NULL) != 0) {
        iprintf("Error: %s: %s.\n", path, shell_strerror(errno));
        return -1;
    }

    Script* script = Script_Create();
    const int err = _Shell_ExecuteString(self, text, script, false);

    free(text);
    Script_Destroy(script);
    return (err == 0) ? 0 : -1;
}
