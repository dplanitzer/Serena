// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Job.h"
#include "CommandStream.h"
#include "Foreground.h"
#include "Interpreter.h"
#include "Script.h"
#include "VM.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>
#include <serena/clock.h>

// The interpreter checks how much is left. So this only limits how deep things may be nested
#define JOB_STACK_SIZE  (16 * 1024)

// An external command that has not quit after this time is terminated
#define QUIT_TIMEOUT_MS 2000


static dispatch_t   gDispatcher;    // Created by the first job, which can only be started by the main VM
static atomic_int   gJobCount;      // Jobs that are not done yet


////////////////////////////////////////////////////////////////////////////////
// Job
////////////////////////////////////////////////////////////////////////////////

static int create_dispatcher(void)
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_ELASTIC_CONCURRENT_UTILITY(MAX_JOBS);

    if (gDispatcher == NULL) {
        attr.stackSize = JOB_STACK_SIZE;
        gDispatcher = dispatch_create(&attr);
    }
    return (gDispatcher) ? 0 : errno;
}

// A job must not wait in the queue of the dispatcher: a job that waits for its own jobs keeps
// a worker busy. Nested jobs would wait forever if there were no worker left.
static bool reserve_job(void)
{
    if (atomic_int_fetch_add(&gJobCount, 1) < MAX_JOBS) {
        return true;
    }

    (void)atomic_int_fetch_sub(&gJobCount, 1);
    return false;
}

// Returns the time at which a job that was asked to stop now is stopped by force.
static void get_quit_deadline(nanotime_t* _Nonnull deadline)
{
    nanotime_t now, timeout;

    (void)clock_time(CLOCK_MONOTONIC, &now);
    nanotime_from_ms(&timeout, QUIT_TIMEOUT_MS);
    nanotime_add(deadline, &now, &timeout);
}

static bool Job_IsDone(Job* _Nonnull self)
{
    return (atomic_int_load(&self->isDone) != 0) ? true : false;
}

bool Job_IsSuspended(Job* _Nonnull self)
{
    // Only the vcpu of the scope changes this
    return (!Job_IsDone(self) && self->vm->interrupt.isSuspended) ? true : false;
}

// Runs on a worker of the dispatcher
static void Job_Run(dispatch_item_t _Nonnull item)
{
    Job* self = (Job*)item;
    // The owner may be gone once 'isDone' is set
    const int ownerMonitor = self->ownerMonitor;

    if (self->stream) {
        bool isDetached;

        self->err = CommandStream_Run(self->stream, false, &isDetached);
        Stream_Release(self->stream);
        if (Interrupt_WasRaised(&self->vm->interrupt)) {
            self->err = EINTERRUPTED;
        }
    }
    else {
        self->err = Interpreter_ExecuteBackground(self->interpreter, self->script, self->expr);
    }
    fflush(self->vm->out);

    (void)atomic_int_fetch_sub(&gJobCount, 1);
    atomic_int_store(&self->isDone, 1);
    Interrupt_WakeUp(ownerMonitor);
}

static void Job_Destroy(Job* _Nonnull self)
{
    Interpreter_Destroy(self->interpreter);
    VM_Destroy(self->vm);
    Script_Release(self->script);
    free(self);
}

static int Job_Create(VM* _Nonnull vm, Script* _Nonnull script, Expression* _Nonnull expr, Job* _Nullable * _Nonnull pOutSelf)
{
    VM* jobVM;
    const int err = VM_CreateBackground(vm, &jobVM);

    *pOutSelf = NULL;
    if (err != 0) {
        return err;
    }

    Job* self = calloc(1, sizeof(Job));
    self->item.func = Job_Run;
    self->vm = jobVM;
    self->interpreter = Interpreter_Create(jobVM);
    Script_Retain(script);
    self->script = script;
    self->expr = expr;
    self->ownerMonitor = vm->interrupt.monitor;
    atomic_init(&self->isDone, 0);

    *pOutSelf = self;
    return 0;
}


////////////////////////////////////////////////////////////////////////////////
// JobScope
////////////////////////////////////////////////////////////////////////////////

void JobScope_Init(JobScope* _Nonnull self, JobScope* _Nullable parent)
{
    self->parent = parent;
    self->jobs = NULL;
    self->tryCount = 0;
    self->isPrompt = false;
}

// A suspended job doesn't count because it may never end.
static bool JobScope_HasRunningJob(const JobScope* _Nonnull self)
{
    for (Job* job = self->jobs; job; job = job->next) {
        if (!Job_IsDone(job) && !Job_IsSuspended(job)) {
            return true;
        }
    }
    return false;
}

// Removes the job to which 'pp' points. The job has to be done.
static void JobScope_RemoveJob(Job* _Nonnull * _Nonnull pp)
{
    Job* job = *pp;

    *pp = job->next;

    // The dispatcher may still be busy with the item
    (void)dispatch_item_await(gDispatcher, &job->item);
    Job_Destroy(job);
}

static int JobScope_GetNextNumber(const JobScope* _Nonnull self)
{
    int number = 0;

    for (const Job* job = self->jobs; job; job = job->next) {
        if (job->number > number) {
            number = job->number;
        }
    }
    return number + 1;
}

static void JobScope_AddJob(JobScope* _Nonnull self, Job* _Nonnull job)
{
    Job** pp = &self->jobs;

    while (*pp) {
        pp = &(*pp)->next;
    }
    *pp = job;
}

int JobScope_StartJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, struct Script* _Nonnull script, struct Expression* _Nonnull expr)
{
    Job* job;
    int err = create_dispatcher();

    if (err != 0) {
        return err;
    }
    if (Interrupt_CreateMonitor(&vm->interrupt) != 0) {
        return errno;
    }

    for (;;) {
        // Check this first. The job that has just finished may have made room for ours
        const bool hasRunningJob = JobScope_HasRunningJob(self);

        if (self->isPrompt) {
            JobScope_ReportEnded(self);
        }
        else {
            JobScope_RemoveSucceeded(self);
        }
        if (reserve_job()) {
            break;
        }
        if (!hasRunningJob) {
            return ETOOMANYJOBS;
        }
        if (Interrupt_WasRaised(&vm->interrupt)) {
            return EINTERRUPTED;
        }
        (void)Interrupt_Wait(&vm->interrupt, NULL);
    }

    // Keep the output in order
    fflush(vm->out);

    err = Job_Create(vm, script, expr, &job);
    if (err == 0 && self->isPrompt) {
        // The number has to show up before the output of the job
        job->number = JobScope_GetNextNumber(self);
        fiprintf(stdout, "Job %d started\n", job->number);
        fflush(stdout);
    }
    if (err == 0 && dispatch_item_async(gDispatcher, DISPATCH_SUBMIT_AWAITABLE, &job->item) != 0) {
        err = errno;
        Job_Destroy(job);
    }
    if (err != 0) {
        (void)atomic_int_fetch_sub(&gJobCount, 1);
        return err;
    }

    JobScope_AddJob(self, job);
    return 0;
}

void JobScope_RemoveSucceeded(JobScope* _Nonnull self)
{
    Job** pp = &self->jobs;

    while (*pp) {
        if (Job_IsDone(*pp) && (*pp)->err == 0) {
            JobScope_RemoveJob(pp);
        }
        else {
            pp = &(*pp)->next;
        }
    }
}

int JobScope_TakeFailure(JobScope* _Nonnull self, struct VM* _Nonnull vm)
{
    for (Job** pp = &self->jobs; *pp; pp = &(*pp)->next) {
        Job* job = *pp;

        if (Job_IsDone(job) && job->err != 0) {
            const int err = job->err;

            VM_ClearException(vm);
            vm->exception = job->vm->exception;
            memset(&job->vm->exception, 0, sizeof(Exception));
            JobScope_RemoveJob(pp);
            return err;
        }
    }

    return 0;
}

int JobScope_Wait(JobScope* _Nonnull self, struct VM* _Nonnull vm)
{
    for (;;) {
        JobScope_RemoveSucceeded(self);

        const int err = JobScope_TakeFailure(self, vm);
        if (err != 0 || self->jobs == NULL) {
            return err;
        }
        if (Interrupt_WasRaised(&vm->interrupt)) {
            return EINTERRUPTED;
        }
        (void)Interrupt_Wait(&vm->interrupt, NULL);
    }
}

static void JobScope_InterruptAll(JobScope* _Nonnull self, bool isForced)
{
    for (Job* job = self->jobs; job; job = job->next) {
        if (!Job_IsDone(job)) {
            Interrupt_Stop(&job->vm->interrupt, isForced);
        }
    }
}

void JobScope_StopAll(JobScope* _Nonnull self, struct VM* _Nonnull vm)
{
    nanotime_t deadline;
    bool isForced = false;

    if (self->jobs == NULL) {
        return;
    }

    JobScope_InterruptAll(self, false);
    get_quit_deadline(&deadline);

    for (;;) {
        while (self->jobs && Job_IsDone(self->jobs)) {
            JobScope_RemoveJob(&self->jobs);
        }
        if (self->jobs == NULL) {
            break;
        }

        if (!Interrupt_Wait(&vm->interrupt, (isForced) ? NULL : &deadline) && !isForced) {
            JobScope_InterruptAll(self, true);
            isForced = true;
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// Jobs of the Prompt
////////////////////////////////////////////////////////////////////////////////

int JobScope_AdoptCommand(JobScope* _Nonnull self, struct VM* _Nonnull vm, struct Script* _Nonnull script, struct Expression* _Nonnull expr, struct Stream* _Nonnull stream)
{
    Job* job;
    int err = create_dispatcher();

    if (err != 0) {
        return err;
    }
    if (!reserve_job()) {
        return ETOOMANYJOBS;
    }

    err = Job_Create(vm, script, expr, &job);
    if (err == 0) {
        job->number = JobScope_GetNextNumber(self);
        job->stream = stream;
        job->isNewlySuspended = true;

        // The commands are already suspended. So there's no need to suspend them again
        CommandStream_MoveToVM(stream, job->vm);
        job->vm->interrupt.isSuspended = true;

        if (dispatch_item_async(gDispatcher, DISPATCH_SUBMIT_AWAITABLE, &job->item) != 0) {
            err = errno;
            CommandStream_MoveToVM(stream, vm);
            Job_Destroy(job);
        }
    }
    if (err != 0) {
        (void)atomic_int_fetch_sub(&gJobCount, 1);
        return err;
    }

    JobScope_AddJob(self, job);
    return 0;
}

void Job_SetSuspended(Job* _Nonnull self, bool isSuspended)
{
    Interrupt_SetSuspended(&self->vm->interrupt, isSuspended);
    // The user knows about it
    self->isNewlySuspended = false;
}

const char* _Nonnull Job_GetStateName(Job* _Nonnull self)
{
    if (!Job_IsDone(self)) {
        return (Job_IsSuspended(self)) ? "suspended" : "running";
    }

    switch (self->err) {
        case 0:             return "done";
        case EINTERRUPTED:  return "stopped";
        default:            return "failed";
    }
}

void JobScope_UpdateStates(JobScope* _Nonnull self)
{
    for (Job* job = self->jobs; job; job = job->next) {
        if (!Job_IsDone(job) && !Job_IsSuspended(job)) {
            Interrupt* interrupt = &job->vm->interrupt;
            InterruptState state;

            Interrupt_GetState(interrupt, &state);
            if (state.isCommandSuspended) {
                Interrupt_AcceptSuspension(interrupt);
                job->isNewlySuspended = true;
            }
        }
    }
}

void JobScope_ReportEnded(JobScope* _Nonnull self)
{
    Job** pp = &self->jobs;

    JobScope_UpdateStates(self);
    while (*pp) {
        Job* job = *pp;

        if (!Job_IsDone(job)) {
            if (job->isNewlySuspended) {
                fiprintf(stdout, "Job %d suspended: %s\n", job->number, job->expr->text);
                fflush(stdout);
                job->isNewlySuspended = false;
            }
            pp = &job->next;
            continue;
        }

        fiprintf(stdout, "Job %d %s: %s\n", job->number, Job_GetStateName(job), job->expr->text);
        fflush(stdout);
        if (job->err != 0 && job->err != EINTERRUPTED) {
            // Always print the error, even if an external command has already reported it.
            // Its message may be far away or it may have gone to a file
            job->vm->exception.isReported = false;
            VM_PrintException(job->vm, job->err, true);
        }
        JobScope_RemoveJob(pp);
    }
}

Job* _Nullable JobScope_GetJob(JobScope* _Nonnull self, int number)
{
    Job* job = self->jobs;

    while (job && job->number != number) {
        job = job->next;
    }
    return job;
}

// Wakes up the VM with the event monitor 'monitor' when the state of a job changes.
static void JobScope_SetObserver(JobScope* _Nonnull self, int monitor)
{
    for (Job* job = self->jobs; job; job = job->next) {
        Interrupt_SetObserver(&job->vm->interrupt, monitor);
    }
}

void JobScope_WaitForJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nullable job)
{
    JobScope_SetObserver(self, vm->interrupt.monitor);

    for (;;) {
        JobScope_UpdateStates(self);
        if ((job) ? Job_IsDone(job) || Job_IsSuspended(job) : !JobScope_HasRunningJob(self)) {
            break;
        }
        if (Interrupt_WasRaised(&vm->interrupt)) {
            break;
        }
        (void)Interrupt_Wait(&vm->interrupt, NULL);
    }

    JobScope_SetObserver(self, -1);
}

void JobScope_StopJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nonnull job)
{
    nanotime_t deadline;
    bool isForced = false;

    if (Job_IsDone(job)) {
        return;
    }

    Interrupt_Stop(&job->vm->interrupt, false);
    get_quit_deadline(&deadline);

    while (!Job_IsDone(job)) {
        if (!Interrupt_Wait(&vm->interrupt, (isForced) ? NULL : &deadline) && !isForced) {
            Interrupt_Stop(&job->vm->interrupt, true);
            isForced = true;
        }
    }
}

// Removes a job that has ended. Moves its exception to 'vm'.
static int JobScope_FinishJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nonnull job)
{
    int err = job->err;

    if (err != 0) {
        // It had no chance to clean up the terminal
        ft_reset();
    }
    if (err == EINTERRUPTED) {
        // Same as for a command that was started in the foreground
        Interrupt_Raise(&vm->interrupt);
    }
    else if (err != 0) {
        VM_ClearException(vm);
        vm->exception = job->vm->exception;
        memset(&job->vm->exception, 0, sizeof(Exception));

        if (vm->exception.message == NULL) {
            vm->exception.message = strdup(shell_strerror(err));
        }
        err = ERAISED;
    }

    Job** pp = &self->jobs;
    while (*pp != job) {
        pp = &(*pp)->next;
    }
    JobScope_RemoveJob(pp);

    return err;
}

int JobScope_RunInForeground(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nonnull job)
{
    Interrupt* interrupt = &job->vm->interrupt;
    InterruptState state;
    pid_t pgrp = 0;
    bool isSuspendKeyEnabled = false;
    bool isSuspended = false;

    Interrupt_GetState(interrupt, &state);
    if (state.isCommandSuspended) {
        // Somebody else has suspended the commands while the job was in the background
        Interrupt_AcceptSuspension(interrupt);
    }
    Interrupt_SetObserver(interrupt, vm->interrupt.monitor);

    while (!Job_IsDone(job)) {
        Interrupt_GetState(interrupt, &state);

        if (state.pgrp != pgrp) {
            // The job may execute one command after the other. E.g. 'foo (bar)'
            if (pgrp != 0) {
                Foreground_RestoreHotKeys();
                isSuspendKeyEnabled = false;
                Foreground_EndCommand(pgrp, 0);
            }
            pgrp = state.pgrp;
            if (pgrp != 0) {
                (void)Foreground_BeginCommand(pgrp);
            }
            // This may have picked up a wake up. So look at the state again
            continue;
        }
        if (Job_IsSuspended(job)) {
            // The commands own the terminal now
            Job_SetSuspended(job, false);
            continue;
        }
        if (Interrupt_WasRaised(&vm->interrupt)) {
            // Ctrl-C while the job didn't execute an external command
            JobScope_StopJob(self, vm, job);
            break;
        }
        if (state.isCommandSuspended) {
            isSuspended = true;
            break;
        }

        // Nobody would notice that the command was suspended if the job doesn't wait for it
        if (pgrp != 0 && state.isWaiting != isSuspendKeyEnabled) {
            if (state.isWaiting) {
                Foreground_EnableSuspendKey();
            }
            else {
                Foreground_RestoreHotKeys();
            }
            isSuspendKeyEnabled = state.isWaiting;
        }

        (void)Interrupt_Wait(&vm->interrupt, NULL);
    }

    Interrupt_SetObserver(interrupt, -1);
    // Do this before the hot keys start to apply to us
    Foreground_RestoreHotKeys();
    if (pgrp != 0) {
        Foreground_EndCommand(pgrp, 0);
    }

    if (isSuspended) {
        Interrupt_AcceptSuspension(interrupt);
        job->isNewlySuspended = true;
        // The command may have changed the terminal
        ft_reset();
        return 0;
    }
    return JobScope_FinishJob(self, vm, job);
}
