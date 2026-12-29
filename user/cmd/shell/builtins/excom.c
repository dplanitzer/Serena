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
#include <serena/fd.h>
#include <serena/pipe.h>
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

// Spawns a command. The command shares the streams 'inFd', 'outFd' and 'errFd' of the VM.
// If 'pOutFd' is not NULL then stdout is a pipe instead and the caller receives the read
// end of the pipe, which it has to close.
static int spawn_command(const VM* _Nonnull vm, const char* _Nonnull path, char** _Nonnull argv, char** _Nullable envp, pid_t* _Nonnull pOutPid, int* _Nullable pOutFd)
{
    proc_spawnres_t sres;
    proc_spawnattr_t sa;
    proc_spawn_actions_t actions;
    int fds[2];
    const bool hasActions = (pOutFd || vm->inFd != FD_STDIN || vm->outFd != FD_STDOUT || vm->errFd != FD_STDERR) ? true : false;

    if (pOutFd && pipe_create(fds) != 0) {
        return errno;
    }

    if (hasActions) {
        proc_spawn_actions_init(&actions);
        proc_spawn_actions_share_fd(&actions, vm->inFd, FD_STDIN);
        if (pOutFd) {
            // The write end moves to the command. We would never see the end of the output
            // if we would keep it open
            proc_spawn_actions_pass_fd(&actions, fds[PIPE_FD_WRITE], FD_STDOUT);
        }
        else {
            proc_spawn_actions_share_fd(&actions, vm->outFd, FD_STDOUT);
        }
        proc_spawn_actions_share_fd(&actions, vm->errFd, FD_STDERR);
    }

    proc_spawnattr_init(&sa);
    proc_spawnattr_setobserved(&sa, true);
    if (Foreground_IsEnabled()) {
        // Ctrl-C should reach the command but not us
        proc_spawnattr_settype(&sa, SPAWN_GROUP_LEADER);
    }

    const int r = proc_spawn(NULL, path, argv, envp, &sa, (hasActions) ? &actions : NULL, &sres);
    const int err = (r == 0) ? 0 : errno;

    proc_spawnattr_destroy(&sa);
    if (hasActions) {
        proc_spawn_actions_destroy(&actions);
    }
    if (pOutFd) {
        if (err == 0) {
            *pOutFd = fds[PIPE_FD_READ];
        }
        else {
            fd_close(fds[PIPE_FD_READ]);
            fd_close(fds[PIPE_FD_WRITE]);
        }
    }
    if (err == 0) {
        *pOutPid = sres.pid;
    }
    return err;
}

// Reads everything that the command writes to the pipe 'fd'. The caller has to free the
// returned text.
static char* _Nonnull read_output(int fd, size_t* _Nonnull pOutLength)
{
    size_t capacity = 512;
    size_t len = 0;
    char* text = malloc(capacity);

    for (;;) {
        if (len == capacity) {
            capacity *= 2;
            text = realloc(text, capacity);
        }

        const ssize_t r = fd_read(fd, &text[len], capacity - len);
        if (r <= 0) {
            break;
        }
        len += (size_t)r;
    }

    *pOutLength = len;
    return text;
}

// Waits for the command to complete its task and sets the exit status of 'f'. The exit
// status of a command that was terminated is EXIT_FAILURE. The output of the command is
// read from 'fd' and becomes the result of 'f' if 'fd' is not -1. This closes 'fd'.
static int wait_for_command(pid_t pid, int fd, Frame* _Nonnull f)
{
    proc_childstate_t ps;
    char* text = NULL;
    size_t len = 0;

    Foreground_SetCommand(pid);
    if (fd != -1) {
        // Do this first because the command has to wait for us when the pipe is full
        text = read_output(fd, &len);
        fd_close(fd);
    }
    const int err = (proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, pid, 0, &ps) == 0) ? 0 : errno;
    Foreground_SetCommand(0);
    if (err == 0 && text && ps.reason == PROC_REASON_EXITED && ps.u.status == EXIT_SUCCESS) {
        Frame_SetOutputResult(f, text, len);
    }
    free(text);
    if (err != 0) {
        return err;
    }

    if (ps.reason == PROC_REASON_EXITED) {
        f->status = ps.u.status;
        return 0;
    }


    // The command had no chance to clean up the terminal (colors, cursor,
    // non-blocking input, etc)
    ft_reset();
    f->status = EXIT_FAILURE;

    if (ps.reason == PROC_REASON_EVENT && (ps.u.event == PROC_EVT_INTERRUPT || ps.u.event == PROC_EVT_QUIT)) {
        return EINTERRUPTED;
    }
    if (ps.reason == PROC_REASON_EXCEPTION) {
        if (ps.u.excptno == EXCPT_FORCED_ABORT) {
            Frame_SetError(f, "aborted");
        }
        else {
            Frame_SetError(f, "crashed with exception %d", ps.u.excptno);
        }
    }
    else {
        Frame_SetError(f, "terminated");
    }

    return 0;
}

// An external command receives strings only. null has no string representation that the
// command would be able to recognize. So we don't want to run e.g. 'delete $x' if $x is
// null because this would delete a file named 'null'. The word null is just text though.
static bool is_null(const Value* _Nonnull vp)
{
    return (vp->type == kValue_Void && (vp->flags & kValueFlag_Word) == 0) ? true : false;
}

static bool has_null_argument(const Frame* _Nonnull f)
{
    for (size_t i = 0; i < f->argc; i++) {
        const Value* vp = &f->args[i];
        const size_t n = (vp->type == kValue_Array) ? Value_GetCount(vp) : 0;

        if (is_null(vp)) {
            return true;
        }
        for (size_t j = 0; j < n; j++) {
            if (is_null(Value_GetElement(vp, j))) {
                return true;
            }
        }
    }

    return false;
}

// The arguments of an external command
typedef struct CommandLine {
    char** _Nonnull argv;       // NULL terminated
    Value* _Nonnull values;     // Own the strings in 'argv', except for the name of the command
    size_t          count;
} CommandLine;

static void CommandLine_Add(CommandLine* _Nonnull self, const Value* _Nonnull vp)
{
    Value* dp = &self->values[self->count++];

    Value_InitCopy(dp, vp);
    Value_ToString(dp);
    self->argv[self->count] = (char*)Value_GetCharacters(dp);
}

// Converts the arguments to strings. Every element of an array becomes an argument of its
// own. A dictionary and an array inside of an array are passed as JSON text.
static void CommandLine_Init(CommandLine* _Nonnull self, const Frame* _Nonnull f)
{
    size_t count = 0;

    for (size_t i = 0; i < f->argc; i++) {
        count += (f->args[i].type == kValue_Array) ? Value_GetCount(&f->args[i]) : 1;
    }

    self->argv = malloc(sizeof(char*) * (count + 2));
    self->values = malloc(sizeof(Value) * (count + 1));
    self->count = 0;

    self->argv[0] = (char*)f->name;
    for (size_t i = 0; i < f->argc; i++) {
        const Value* vp = &f->args[i];

        if (vp->type == kValue_Array) {
            const size_t n = Value_GetCount(vp);

            for (size_t j = 0; j < n; j++) {
                CommandLine_Add(self, Value_GetElement(vp, j));
            }
        }
        else {
            CommandLine_Add(self, vp);
        }
    }
    self->argv[count + 1] = NULL;
}

static void CommandLine_Deinit(CommandLine* _Nonnull self)
{
    for (size_t i = 0; i < self->count; i++) {
        Value_Deinit(&self->values[i]);
    }
    free(self->values);
    free(self->argv);
}

// Runs an external command. The VM calls this if there is no builtin command with the
// name of the frame. This is the only place that knows how to do this.
int cmd_excom(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char* path = NULL;
    pid_t pid;
    int fd = -1;

    if (has_null_argument(f)) {
        return ETYPEMISMATCH;
    }

    int err = copy_command_path(f->name, &path);
    if (err == 0) {
        CommandLine cl;

        CommandLine_Init(&cl, f);

        // The command writes to the same file or terminal. Keep the output in order
        fflush(vm->out);
        err = spawn_command(vm, path, cl.argv, EnvironCache_GetEnvironment(vm->environCache), &pid, (f->isCaptured) ? &fd : NULL);
        CommandLine_Deinit(&cl);
    }
    free(path);

    if (err == 0) {
        err = wait_for_command(pid, fd, f);
    }

    return (err == ENOENT) ? ENOCMD : err;
}
