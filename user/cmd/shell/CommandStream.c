// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "CommandStream.h"
#include "Foreground.h"
#include "VM.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/evm.h>
#include <serena/exception.h>
#include <serena/fd.h>
#include <serena/pipe.h>
#include <serena/proc_event.h>
#include <serena/proc_spawn.h>
#include <serena/proc_waitchild.h>


// The process group of the commands in a pipe. It is the foreground group while the shell waits
// for one of its commands. The shell has to see a Ctrl-C itself while it is doing something
// else with the data.
typedef struct CommandGroup {
    int32_t retainCount;
    pid_t   pgrp;
    int     waitCount;      // > 0 if the shell waits for a command
    bool    isBackground;   // Never becomes the foreground group of the terminal
    pid_t   previous;       // Foreground group before the shell has started to wait
} CommandGroup;


typedef struct CommandStream {
    Stream                  super;
    VM* _Nonnull _Weak      vm;
    char* _Nonnull          name;
    CommandGroup* _Nullable group;          // NULL if the command is in the group of the shell or if it is done
    pid_t                   pid;
    InterruptProcess        process;
    int                     inFd;           // We write the input to this pipe. -1 if there is no (more) input
    int                     outFd;          // We read the output from this pipe. -1 if there is no (more) output
    int                     monitor;        // Waits for both pipes. -1 if there is only one pipe

    TextReader              input;          // There's no source if the command uses the stdin of the VM
    int                     inputErr;       // The input stream has failed
    bool                    canDetach;      // Ctrl-Z ends the waiting
    bool                    isDetached;     // The user has pressed Ctrl-Z

    char                    buffer[1024];
} CommandStream;


////////////////////////////////////////////////////////////////////////////////
// Process Group
////////////////////////////////////////////////////////////////////////////////

static CommandGroup* _Nonnull CommandGroup_Create(pid_t pgrp, bool isBackground)
{
    CommandGroup* self = malloc(sizeof(CommandGroup));

    self->retainCount = 1;
    self->pgrp = pgrp;
    self->isBackground = isBackground;
    self->waitCount = 0;
    self->previous = 0;
    return self;
}

static void CommandGroup_Release(CommandGroup* _Nullable self)
{
    if (self) {
        self->retainCount--;
        if (self->retainCount == 0) {
            free(self);
        }
    }
}

// Interrupts the commands if the user has pressed Ctrl-C in the meantime.
static void CommandGroup_BeginWait(CommandGroup* _Nullable self)
{
    if (self && !self->isBackground && self->waitCount++ == 0) {
        self->previous = Foreground_BeginCommand(self->pgrp);
    }
}

static void CommandGroup_EndWait(CommandGroup* _Nullable self)
{
    if (self && !self->isBackground && --self->waitCount == 0) {
        Foreground_EndCommand(self->pgrp, self->previous);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Writing the Input
////////////////////////////////////////////////////////////////////////////////

static void close_fd(int* _Nonnull pFd)
{
    if (*pFd != -1) {
        (void)fd_close(*pFd);
        *pFd = -1;
    }
}

// Writes the next part of the input to the command. Closes 'inFd' at the end of the input and
// if the command isn't interested in it anymore. 'inFd' may be non-blocking.
static void CommandStream_WriteInput(CommandStream* _Nonnull self)
{
    TextReader* input = &self->input;

    while (input->length == 0) {
        self->inputErr = TextReader_Next(input);
        if (self->inputErr != 0 || input->text == NULL) {
            // The command sees the end of its input
            close_fd(&self->inFd);
            return;
        }
    }

    const ssize_t r = fd_write(self->inFd, input->text, input->length);
    if (r > 0) {
        input->text += r;
        input->length -= (size_t)r;
    }
    else if (r == 0 || errno != EAGAIN) {
        close_fd(&self->inFd);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Termination
////////////////////////////////////////////////////////////////////////////////

// Returns true if the command has closed its output. We only see this after everybody else
// who had a reference to the write end of the pipe has closed it.
static bool is_hung_up(int fd)
{
    evm_change_t chg;
    evm_event_t evt;
    bool r = false;
    const int monitor = evm_create(0);

    if (monitor != -1) {
        memset(&chg, 0, sizeof(chg));
        chg.op = EVM_OP_ADD;
        chg.type = EVM_SRC_FD;
        chg.id = fd;
        chg.events = FD_EVT_READABLE;

        if (evm_cntl(monitor, &chg, 1) == 1 && evm_wait(monitor, &evt, 1, 0, NULL, 0, &NANOTIME_ZERO) == 1) {
            r = ((evt.events & FD_EVT_HANGUP) != 0) ? true : false;
        }
        (void)fd_close(monitor);
    }

    return r;
}

// Raises an exception if the command has failed.
static int CommandStream_CheckState(CommandStream* _Nonnull self, const proc_childstate_t* _Nonnull ps, bool canRaise)
{
    char* msg = NULL;
    int status = EXIT_FAILURE;
    bool isReported = false;

    if (ps->reason == PROC_REASON_EXITED) {
        if (ps->u.status == EXIT_SUCCESS) {
            return 0;
        }
        if (canRaise) {
            // The command has already told the user what is wrong
            (void)asiprintf(&msg, "failed with exit status %d", ps->u.status);
            status = ps->u.status;
            isReported = true;
        }
    }
    else {
        // The command had no chance to clean up the terminal (colors, cursor,
        // non-blocking input, etc). A background command must not touch it
        if (!self->vm->isBackground) {
            ft_reset();
        }

        if (ps->reason == PROC_REASON_EVENT && (ps->u.event == PROC_EVT_INTERRUPT || ps->u.event == PROC_EVT_QUIT)) {
            // The other commands and the shell should stop too
            Interrupt_Raise(&self->vm->interrupt);
            return EINTERRUPTED;
        }
        if (!canRaise) {
            return 0;
        }
        if (ps->reason == PROC_REASON_EXCEPTION && ps->u.excptno != EXCPT_FORCED_ABORT) {
            (void)asiprintf(&msg, "crashed with exception %d", ps->u.excptno);
        }
        else {
            msg = strdup((ps->reason == PROC_REASON_EXCEPTION) ? "aborted" : "terminated");
        }
    }

    return (canRaise) ? VM_RaiseException(self->vm, self->name, msg, status, isReported) : 0;
}

// Waits until the command of a background VM has terminated. The VM that has brought the job to the
// foreground wants to know if the command is suspended.
static int CommandStream_WaitInBackground(CommandStream* _Nonnull self, proc_childstate_t* _Nonnull ps)
{
    Interrupt* interrupt = &self->vm->interrupt;
    int err = 0;

    Interrupt_SetWaiting(interrupt, true);
    for (;;) {
        if (proc_waitchild(PROC_STATE_ANY, PROC_CHILD_PID, self->pid, 0, ps) != 0) {
            err = errno;
            break;
        }
        if (ps->state == PROC_STATE_TERMINATED) {
            break;
        }
        Interrupt_SetCommandSuspended(interrupt, (ps->state == PROC_STATE_SUSPENDED) ? true : false);
    }
    Interrupt_SetWaiting(interrupt, false);

    return err;
}

// Waits until the command has terminated. Returns true if it was suspended, e.g. with Ctrl-Z, and
// if it should turn into a job.
static bool CommandStream_WaitForEnd(CommandStream* _Nonnull self, proc_childstate_t* _Nonnull ps, int* _Nonnull pOutErr)
{
    if (self->vm->isBackground) {
        *pOutErr = CommandStream_WaitInBackground(self, ps);
        return false;
    }

    // We don't care about suspended commands if there is no job control
    const int wstate = (self->group) ? PROC_STATE_ANY : PROC_STATE_TERMINATED;

    for (;;) {
        *pOutErr = (proc_waitchild(wstate, PROC_CHILD_PID, self->pid, 0, ps) == 0) ? 0 : errno;
        if (*pOutErr != 0 || ps->state == PROC_STATE_TERMINATED) {
            return false;
        }

        if (ps->state == PROC_STATE_SUSPENDED) {
            if (ps->reason == PROC_REASON_EVENT && (ps->u.event == PROC_EVT_BKG_READ || ps->u.event == PROC_EVT_BKG_WRITE)) {
                // It has used the terminal before we were able to move it to the foreground
                (void)proc_sendevent(PROC_TARGET_GROUP, self->group->pgrp, PROC_EVT_RESUME);
                continue;
            }
            if (self->canDetach) {
                return true;
            }
            if (ps->reason == PROC_REASON_EVENT) {
                // Ctrl-Z came at the wrong time. We would wait forever
                (void)proc_sendevent(PROC_TARGET_GROUP, self->group->pgrp, PROC_EVT_RESUME);
            }
        }
    }
}

// Waits until the command and all the commands to its left are done. Returns an error if
// one of them has failed. The leftmost failure wins since it is most likely the reason for
// the other ones.
//
// A command that is still writing at this point has no reader anymore. Whether it fails
// because of this is not interesting. We keep our end of a pipe open while two commands are
// directly connected. So a command that has closed its output did this because it was done
// and not because its reader is gone.
static int CommandStream_Finish(CommandStream* _Nonnull self, bool canRaise)
{
    proc_childstate_t ps;
    bool isCutOff = false;
    int err;

    CommandGroup_BeginWait(self->group);
    close_fd(&self->monitor);
    if (self->outFd != -1) {
        isCutOff = !is_hung_up(self->outFd);
        close_fd(&self->outFd);
    }

    if (isCutOff) {
        close_fd(&self->inFd);
    }
    if (self->inFd != -1) {
        // The command may still be reading even if it has nothing more to say
        (void)fd_setflags(self->inFd, FD_FOP_REMOVE, O_NONBLOCK);
        while (self->inFd != -1) {
            CommandStream_WriteInput(self);
        }
    }

    if (self->canDetach) {
        Foreground_EnableSuspendKey();
    }
    self->isDetached = CommandStream_WaitForEnd(self, &ps, &err);
    if (self->isDetached || self->canDetach || (self->group && !self->group->isBackground && self->group->retainCount == 1)) {
        // Do this before the hot keys start to apply to us
        Foreground_RestoreHotKeys();
    }
    if (self->isDetached) {
        CommandGroup_EndWait(self->group);
        // The command may have changed the terminal
        ft_reset();
        return 0;
    }

    Interrupt_RemoveProcess(&self->vm->interrupt, &self->process);
    CommandGroup_EndWait(self->group);
    CommandGroup_Release(self->group);
    self->group = NULL;

    if (err == 0) {
        // The exception of the input stream must not be replaced
        err = CommandStream_CheckState(self, &ps, (canRaise && !isCutOff && self->inputErr == 0) ? true : false);
    }
    if (self->inputErr != 0 && err != EINTERRUPTED) {
        err = self->inputErr;
    }

    const int closeErr = TextReader_Close(&self->input, canRaise);
    if (closeErr != 0 && err != EINTERRUPTED) {
        err = closeErr;
    }

    return err;
}


////////////////////////////////////////////////////////////////////////////////
// Stream
////////////////////////////////////////////////////////////////////////////////

static int CommandStream_Next(Stream* _Nonnull stream, Value* _Nonnull pOutPiece)
{
    CommandStream* self = (CommandStream*)stream;

    CommandGroup_BeginWait(self->group);

    // Read and write at the same time. The command would stop reading its input if we
    // wouldn't pick up its output, because a pipe is only able to buffer a small amount
    while (self->inFd != -1) {
        evm_event_t evts[2];
        const int n = evm_wait(self->monitor, evts, 2, 0, NULL, 0, NULL);
        bool isReadable = false;
        bool isWritable = false;

        if (n < 0) {
            close_fd(&self->inFd);
            break;
        }

        for (int i = 0; i < n; i++) {
            if (evts[i].id == self->outFd) {
                isReadable = true;
            }
            else {
                isWritable = true;
            }
        }

        if (isReadable) {
            break;
        }
        if (isWritable) {
            CommandStream_WriteInput(self);
        }
    }

    const ssize_t r = fd_read(self->outFd, self->buffer, sizeof(self->buffer));
    CommandGroup_EndWait(self->group);
    if (r > 0) {
        Value_InitString(pOutPiece, self->buffer, (size_t)r, 0);
        return 0;
    }

    close_fd(&self->outFd);
    return CommandStream_Finish(self, true);
}

static int CommandStream_Close(Stream* _Nonnull stream, bool canRaise)
{
    return CommandStream_Finish((CommandStream*)stream, canRaise);
}

static void CommandStream_Deinit(Stream* _Nonnull stream)
{
    CommandStream* self = (CommandStream*)stream;

    TextReader_Deinit(&self->input);
    free(self->name);
}

static const StreamClass gCommandStreamClass = {
    CommandStream_Next,
    CommandStream_Close,
    CommandStream_Deinit
};


// Returns the command whose output is the input of this command.
static CommandStream* _Nullable CommandStream_GetSource(const CommandStream* _Nonnull self)
{
    const Value* input = &self->input.source;

    if (input->type == kValue_Stream && input->u.stream->cls == &gCommandStreamClass) {
        CommandStream* source = (CommandStream*)input->u.stream;

        return (source->outFd != -1) ? source : NULL;
    }
    return NULL;
}

// Creates a monitor that waits for both pipes.
static int CommandStream_CreateMonitor(CommandStream* _Nonnull self)
{
    evm_change_t chg[2];

    self->monitor = evm_create(0);
    if (self->monitor == -1) {
        return errno;
    }

    memset(chg, 0, sizeof(chg));
    chg[0].op = EVM_OP_ADD;
    chg[0].type = EVM_SRC_FD;
    chg[0].id = self->outFd;
    chg[0].events = FD_EVT_READABLE;
    chg[1].op = EVM_OP_ADD;
    chg[1].type = EVM_SRC_FD;
    chg[1].id = self->inFd;
    chg[1].events = FD_EVT_WRITABLE;

    if (evm_cntl(self->monitor, chg, 2) != 2 || fd_setflags(self->inFd, FD_FOP_ADD, O_NONBLOCK) == -1) {
        return errno;
    }
    return 0;
}

static int CommandStream_Spawn(CommandStream* _Nonnull self, const char* _Nonnull path, char* _Nullable * _Nonnull argv, bool hasOutput)
{
    const VM* vm = self->vm;
    CommandStream* source = CommandStream_GetSource(self);
    CommandGroup* group = (source) ? source->group : NULL;
    proc_spawnres_t sres;
    proc_spawnattr_t sa;
    proc_spawn_actions_t actions;
    int inFds[2] = {-1, -1};
    int outFds[2] = {-1, -1};
    int stdinFd = vm->inFd;
    int err = 0;

    if (vm->isBackground && Interrupt_WasRaised(&self->vm->interrupt)) {
        return EINTERRUPTED;
    }

    if (source && source->inFd == -1) {
        // Nobody would write the input of 'source' if we wouldn't read its output
        stdinFd = source->outFd;
    }
    else if (self->input.source.type != kValue_Never) {
        if (pipe_create(inFds) != 0) {
            return errno;
        }
        self->inFd = inFds[PIPE_FD_WRITE];
    }
    if (hasOutput) {
        if (pipe_create(outFds) != 0) {
            err = errno;
        }
        else {
            self->outFd = outFds[PIPE_FD_READ];
        }
    }
    if (err == 0 && self->inFd != -1 && self->outFd != -1) {
        err = CommandStream_CreateMonitor(self);
    }

    if (err == 0) {
        proc_spawn_actions_init(&actions);
        // The ends of the pipes that we do not use move to the command. We would never see the
        // end of the output if we would keep our reference
        if (inFds[PIPE_FD_READ] != -1) {
            proc_spawn_actions_pass_fd(&actions, inFds[PIPE_FD_READ], FD_STDIN);
        }
        else {
            proc_spawn_actions_share_fd(&actions, stdinFd, FD_STDIN);
        }
        if (hasOutput) {
            proc_spawn_actions_pass_fd(&actions, outFds[PIPE_FD_WRITE], FD_STDOUT);
        }
        else {
            proc_spawn_actions_share_fd(&actions, vm->outFd, FD_STDOUT);
        }
        proc_spawn_actions_share_fd(&actions, vm->errFd, FD_STDERR);
        if (vm->wdPath) {
            proc_spawn_actions_setcwd(&actions, vm->wdPath);
        }

        proc_spawnattr_init(&sa);
        proc_spawnattr_setobserved(&sa, true);
        if (group) {
            proc_spawnattr_settype(&sa, SPAWN_GROUP_MEMBER);
            proc_spawnattr_setpgrp(&sa, group->pgrp);
        }
        else if (Foreground_IsEnabled()) {
            // Ctrl-C should reach the command but not us
            proc_spawnattr_settype(&sa, SPAWN_GROUP_LEADER);
        }

        if (proc_spawn(NULL, path, argv, EnvironCache_GetEnvironment(vm->environCache), &sa, &actions, &sres) != 0) {
            err = errno;
        }

        proc_spawnattr_destroy(&sa);
        proc_spawn_actions_destroy(&actions);
    }

    if (err != 0) {
        close_fd(&self->monitor);
        close_fd(&self->inFd);
        close_fd(&self->outFd);
        close_fd(&inFds[PIPE_FD_READ]);
        close_fd(&outFds[PIPE_FD_WRITE]);
        return err;
    }

    self->pid = sres.pid;
    if (group) {
        group->retainCount++;
        self->group = group;
    }
    else if (Foreground_IsEnabled()) {
        self->group = CommandGroup_Create(sres.pid, vm->isBackground);
    }
    Interrupt_AddProcess(&self->vm->interrupt, &self->process, sres.pid, (self->group) ? self->group->pgrp : 0);

    return 0;
}

int CommandStream_Create(struct VM* _Nonnull vm, const char* _Nonnull name, const char* _Nonnull path, char* _Nullable * _Nonnull argv, const Value* _Nullable input, bool hasOutput, Stream* _Nullable * _Nonnull pOutStream)
{
    CommandStream* self = calloc(1, sizeof(CommandStream));

    Stream_Init(&self->super, &gCommandStreamClass, kStreamKind_Output);
    self->vm = vm;
    self->name = strdup(name);
    self->inFd = -1;
    self->outFd = -1;
    self->monitor = -1;
    TextReader_Init(&self->input, input, true);

    const int err = CommandStream_Spawn(self, path, argv, hasOutput);
    if (err != 0) {
        // There's no command to wait for
        self->super.isDone = true;
        Stream_Release(&self->super);
        *pOutStream = NULL;
        return err;
    }

    *pOutStream = &self->super;
    return 0;
}

// Returns the command to the left in the pipe. NULL if there is none or if it isn't an external
// command.
static CommandStream* _Nullable CommandStream_GetLeftCommand(const CommandStream* _Nonnull self)
{
    const Value* input = &self->input.source;

    return (input->type == kValue_Stream && input->u.stream->cls == &gCommandStreamClass) ? (CommandStream*)input->u.stream : NULL;
}

// Returns true if the commands do not depend on the shell to get their input.
static bool CommandStream_IsIndependent(const CommandStream* _Nonnull self)
{
    while (self->group && self->inFd == -1) {
        if (self->input.source.type == kValue_Never) {
            return true;
        }

        self = CommandStream_GetLeftCommand(self);
        if (self == NULL) {
            break;
        }
    }
    return false;
}

int CommandStream_Run(Stream* _Nonnull stream, bool canDetach, bool* _Nonnull pOutIsDetached)
{
    CommandStream* self = (CommandStream*)stream;

    self->canDetach = (canDetach && CommandStream_IsIndependent(self)) ? true : false;
    self->isDetached = false;
    const int err = Stream_Close(stream, true);

    if (self->isDetached) {
        // Not closed yet
        stream->isDone = false;
    }
    *pOutIsDetached = self->isDetached;

    return err;
}

void CommandStream_Resume(Stream* _Nonnull stream)
{
    const CommandStream* self = (const CommandStream*)stream;

    if (self->group) {
        (void)proc_sendevent(PROC_TARGET_GROUP, self->group->pgrp, PROC_EVT_RESUME);
    }
}

void CommandStream_MoveToVM(Stream* _Nonnull stream, struct VM* _Nonnull vm)
{
    CommandStream* self = (CommandStream*)stream;

    while (self) {
        Interrupt_RemoveProcess(&self->vm->interrupt, &self->process);
        self->vm = vm;
        if (self->group) {
            self->group->isBackground = vm->isBackground;
        }
        Interrupt_AddProcess(&vm->interrupt, &self->process, self->pid, (self->group) ? self->group->pgrp : 0);

        self = CommandStream_GetLeftCommand(self);
    }
}
