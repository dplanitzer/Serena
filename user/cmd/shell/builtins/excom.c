// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Foreground.h"
#include "VM.h"
#include <errno.h>
#include <flowterm.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/exception.h>
#include <serena/proc_event.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>


static const char gSearchPath[] = "/System/Commands/";


static bool should_use_search_path(const char* _Nonnull path)
{
    // Series of dots with at least one slash
    while (*path == '.') {
        path++;
    }

    if (*path == '/') {
        return false;
    }

    return true;
}

// Returns the path of the executable for the command 'name'. The caller has to free it.
static int copy_command_path(const char* _Nonnull name, char* _Nullable * _Nonnull pOutPath)
{
    const char* searchPath = (should_use_search_path(name)) ? gSearchPath : "";
    const size_t pathLen = strlen(searchPath) + strlen(name);

    *pOutPath = NULL;
    if (pathLen > PATH_MAX - 1) {
        return ENAMETOOLONG;
    }

    char* path = malloc(pathLen + 1);
    strcpy(path, searchPath);
    strcat(path, name);

    *pOutPath = path;
    return 0;
}

static int spawn_command(const char* _Nonnull path, char** _Nonnull argv, char** _Nullable envp, pid_t* _Nonnull pOutPid)
{
    proc_spawnres_t sres;
    proc_spawnattr_t sa;

    proc_spawnattr_init(&sa);
    proc_spawnattr_setobserved(&sa, true);
    if (Foreground_IsEnabled()) {
        // Ctrl-C should reach the command but not us
        proc_spawnattr_settype(&sa, SPAWN_GROUP_LEADER);
    }

    const int r = proc_spawn(NULL, path, argv, envp, &sa, NULL, &sres);
    const int err = (r == 0) ? 0 : errno;

    proc_spawnattr_destroy(&sa);
    if (err == 0) {
        *pOutPid = sres.pid;
    }
    return err;
}

// Waits for the command to complete its task and returns its exit status. The exit
// status of a command that was terminated is EXIT_FAILURE.
static int wait_for_command(pid_t pid, const char* _Nonnull name, int* _Nonnull pOutStatus)
{
    proc_childstate_t ps;

    Foreground_SetCommand(pid);
    const int err = (proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps) == 0) ? 0 : errno;
    Foreground_SetCommand(0);
    if (err != 0) {
        return err;
    }

    if (ps.reason == PROC_REASON_EXITED) {
        *pOutStatus = ps.u.status;
        return 0;
    }


    // The command had no chance to clean up the terminal (colors, cursor,
    // non-blocking input, etc)
    ft_reset();
    *pOutStatus = EXIT_FAILURE;

    if (ps.reason == PROC_REASON_EVENT && (ps.u.event == PROC_EVT_INTERRUPT || ps.u.event == PROC_EVT_QUIT)) {
        return EINTERRUPTED;
    }
    if (ps.reason == PROC_REASON_EXCEPTION) {
        if (ps.u.excptno == EXCPT_FORCED_ABORT) {
            fiprintf(stderr, "%s aborted.\n", name);
        }
        else {
            fiprintf(stderr, "%s crashed: %d\n", name, ps.u.excptno);
        }
    }

    return 0;
}

// An external command receives strings only. nil has no string representation that the
// command would be able to recognize. So we don't want to run e.g. 'delete $x' if $x is
// nil because this would delete a file named 'nil'. The word nil is just text though.
static bool has_nil_argument(const Frame* _Nonnull f)
{
    for (size_t i = 0; i < f->argc; i++) {
        const Value* vp = &f->args[i];

        if (vp->type == kValue_Void && (vp->flags & kValueFlag_Word) == 0) {
            return true;
        }
    }

    return false;
}

// Converts the arguments to strings and returns them as a NULL terminated table. The
// caller has to free the table. The strings belong to the frame.
static char** _Nonnull create_argv(Frame* _Nonnull f)
{
    char** argv = malloc(sizeof(char*) * (f->argc + 2));

    argv[0] = (char*)f->name;
    for (size_t i = 0; i < f->argc; i++) {
        Value_ToString(&f->args[i]);
        argv[i + 1] = (char*)Value_GetCharacters(&f->args[i]);
    }
    argv[f->argc + 1] = NULL;

    return argv;
}

// Runs an external command. The VM calls this if there is no builtin command with the
// name of the frame. This is the only place that knows how to do this.
int cmd_excom(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char* path = NULL;
    pid_t pid;

    if (has_nil_argument(f)) {
        return ETYPEMISMATCH;
    }

    int err = copy_command_path(f->name, &path);
    if (err == 0) {
        char** argv = create_argv(f);

        // The command writes to the same file or terminal. Keep the output in order
        fflush(vm->out);
        err = spawn_command(path, argv, EnvironCache_GetEnvironment(vm->environCache), &pid);
        free(argv);
    }
    free(path);

    if (err == 0) {
        // XXX the result is always Void for now (will change once we got value capture support)
        err = wait_for_command(pid, f->name, &f->status);
    }

    return (err == ENOENT) ? ENOCMD : err;
}
