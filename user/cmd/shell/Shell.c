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


ShellRef _Nonnull Shell_Create(void)
{
    ShellRef self = calloc(1, sizeof(Shell));

    self->parser = Parser_Create();
    self->vm = VM_Create();
    self->interpreter = Interpreter_Create(self->vm);

    return self;
}

void Shell_MakeInteractive(ShellRef _Nonnull self)
{
    rl_create_info_t info;

    info.tag = RL_CREATE_STRUCT_TAG;
    info.flags = 0;
    info.x = 0;
    info.width = RL_SCREEN_WIDTH;
    info.max_history_count = 10;
    info.prompt = ">";
    info.term = NULL;

    self->lineReader = rl_create(&info);
    self->vm->lineReader = self->lineReader;
}

void Shell_Destroy(ShellRef _Nullable self)
{
    if (self) {
        Interpreter_Destroy(self->interpreter);
        self->interpreter = NULL;
        VM_Destroy(self->vm);
        self->vm = NULL;
        Parser_Destroy(self->parser);
        self->parser = NULL;
        rl_destroy(self->lineReader);
        self->lineReader = NULL;
        free(self);
    }
}

// Reports an error that no one has caught. An external command that has failed already
// printed a message. So we only point out where this happened in a script and stay quiet
// if the user has entered the command at the prompt.
static void _Shell_PrintError(ShellRef _Nonnull self, int err, bool isInteractive)
{
    const Exception* ex = &self->vm->exception;

    if (ex->isReported && isInteractive) {
        return;
    }

    fflush(self->vm->out);
    fputs("Error: ", stderr);

    if (!isInteractive && ex->line > 0) {
        fiprintf(stderr, "line %d: ", ex->line);
    }
    if (ex->command) {
        const char* sp = strrchr(ex->command, '/');

        fiprintf(stderr, (ex->isReported) ? "%s failed.\n" : "%s: ", (sp) ? sp + 1 : ex->command);
    }
    if (ex->isReported) {
        return;
    }

    fiprintf(stderr, "%s.\n", (ex->message) ? ex->message : shell_strerror(err));
}

// Returns the exit status of a script that was stopped by the error 'err'.
static int _Shell_GetExitStatus(ShellRef _Nonnull self, int err)
{
    if (err == 0) {
        return EXIT_SUCCESS;
    }

    return (self->vm->exception.status != 0) ? self->vm->exception.status : EXIT_FAILURE;
}

// Parses and executes 'str'. Errors are reported to the user. Returns the error
// that stopped the execution, or 0.
static int _Shell_ExecuteString(ShellRef _Nonnull self, const char* _Nonnull str, Script* _Nonnull script, bool isInteractive)
{
    int err = 0;
    const ExecuteOptions options = (isInteractive) ? kExecute_Interactive : kExecute_PushScope;

    Script_Reset(script);
    VM_ClearException(self->vm);

    err = Parser_Parse(self->parser, str, script);
    if (err == 0) {
        err = Interpreter_Execute(self->interpreter, script, options);
    }

    if (err == EINTERRUPTED) {
        // The terminal has discarded the output that it hadn't shown yet. This may
        // have included changes to the cursor, colors, etc.
        ft_reset();

        // The command may also have been in the middle of a line.
        // _Shell_BeginPromptLine() takes care of this if it is able to
        if (!isInteractive || !ft_hascap(FT_CAP_AUTOWRAP)) {
            putchar('\n');
        }
    }
    else if (err != 0) {
        _Shell_PrintError(self, err, isInteractive);
    }

    return err;
}

// Reports the background commands that have failed since the last prompt.
static void _Shell_PrintBackgroundErrors(ShellRef _Nonnull self)
{
    int err;

    while ((err = Interpreter_TakePromptFailure(self->interpreter)) != 0) {
        if (err != EINTERRUPTED) {
            _Shell_PrintError(self, err, true);
        }
        VM_ClearException(self->vm);
    }
}

// Moves the cursor to the first column of an empty line. Stays in the current line
// if the last command has finished its output with a newline. Otherwise marks the
// end of the output with an inverse '%' and moves on to the next line.
//
// This works without asking the terminal for the cursor position, which would be
// slow. We print exactly as many characters as fit in a line:
// - cursor is in the first column: the characters fill the current line. The
//   terminal doesn't wrap before the next character is printed and thus the CR takes
//   us back to the start of the same line. The prompt then replaces the '%'
// - cursor is in any other column: the characters wrap around to the next line and
//   the CR takes us to the start of that line
//
// Does nothing if the terminal isn't able to wrap lines. The spaces would erase the
// end of the output in this case.
static void _Shell_BeginPromptLine(void)
{
    int w, h;

    if (!ft_hascap(FT_CAP_AUTOWRAP)) {
        return;
    }

    ft_screensize(&w, &h);

    // The command may have left the terminal in a different state
    ft_insertmode(FT_OFF);
    ft_autowrap(FT_ON);
    ft_resetstyle();

    ft_style(FT_INVERSE, NULL, NULL);
    ft_putc('%');
    ft_resetstyle();
    ft_hline(' ', w - 1);
    ft_putc('\r');
}

int Shell_Run(ShellRef _Nonnull self)
{
    if (self->lineReader == NULL) {
        errno = EINVAL;
        return -1;
    }

    Script* script = Script_Create();

    while (true) {
        _Shell_PrintBackgroundErrors(self);
        _Shell_BeginPromptLine();
        const char* line = rl_readline(self->lineReader);

        putchar('\n');
        if (rl_status(self->lineReader) == RL_STATUS_HUNGUP) {
            // The terminal is gone
            break;
        }

        Foreground_Begin();
        _Shell_ExecuteString(self, line, script, true);    // No script scope in interactive mode
        Foreground_End();

        if (Script_IsShared(script)) {
            // The line has declared a function that needs the script
            Script_Release(script);
            script = Script_Create();
        }
    }

    Script_Release(script);
    errno = EIO;
    return -1;
}

int Shell_RunContentsOfString(ShellRef _Nonnull self, const char* _Nonnull str)
{
    Script* script = Script_Create();
    const int err = _Shell_ExecuteString(self, str, script, false);

    Script_Release(script);
    return _Shell_GetExitStatus(self, err);
}

int Shell_RunContentsOfFile(ShellRef _Nonnull self, const char* _Nonnull path)
{
    char* text = NULL;

    if (read_contents_of_file(NULL, path, &text, NULL) != 0) {
        fiprintf(stderr, "Error: %s: %s.\n", path, shell_strerror(errno));
        return EXIT_FAILURE;
    }

    Script* script = Script_Create();
    const int err = _Shell_ExecuteString(self, text, script, false);

    free(text);
    Script_Release(script);
    return _Shell_GetExitStatus(self, err);
}
