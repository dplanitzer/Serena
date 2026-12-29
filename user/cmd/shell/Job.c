// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Job.h"
#include "Interpreter.h"
#include "Script.h"
#include "VM.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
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

static bool Job_IsDone(Job* _Nonnull self)
{
    return (atomic_int_load(&self->isDone) != 0) ? true : false;
}

// Runs on a worker of the dispatcher
static void Job_Run(dispatch_item_t _Nonnull item)
{
    Job* self = (Job*)item;
    // The owner may be gone once 'isDone' is set
    const int ownerMonitor = self->ownerMonitor;

    self->err = Interpreter_ExecuteBackground(self->interpreter, self->script, self->expr);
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

static bool JobScope_HasRunningJob(const JobScope* _Nonnull self)
{
    for (Job* job = self->jobs; job; job = job->next) {
        if (!Job_IsDone(job)) {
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

        JobScope_RemoveSucceeded(self);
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
    if (err == 0 && dispatch_item_async(gDispatcher, DISPATCH_SUBMIT_AWAITABLE, &job->item) != 0) {
        err = errno;
        Job_Destroy(job);
    }
    if (err != 0) {
        (void)atomic_int_fetch_sub(&gJobCount, 1);
        return err;
    }

    Job** pp = &self->jobs;
    while (*pp) {
        pp = &(*pp)->next;
    }
    *pp = job;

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
    nanotime_t now, timeout, deadline;
    bool isForced = false;

    if (self->jobs == NULL) {
        return;
    }

    JobScope_InterruptAll(self, false);
    (void)clock_time(CLOCK_MONOTONIC, &now);
    nanotime_from_ms(&timeout, QUIT_TIMEOUT_MS);
    nanotime_add(&deadline, &now, &timeout);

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
