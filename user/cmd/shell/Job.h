// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Job_h
#define Job_h

#include "Interrupt.h"
#include <dispatch.h>
#include <stdbool.h>
#include <ext/atomic.h>

struct Expression;
struct Interpreter;
struct Script;
struct VM;


// The shell never runs more background commands than this at the same time
#define MAX_JOBS    16


// A background command: 'expr&'. It has a VM and an interpreter of its own and it runs on a
// vcpu of a dispatcher.
//
// A job belongs to the scope that has started it. Only the vcpu of this scope may call the
// functions below. It has to wait until the job is done before it destroys the job. So a job
// never outlives its scope.
typedef struct Job {
    struct dispatch_item            item;
    struct Job* _Nullable           next;           // Next job of the scope
    struct VM* _Nonnull             vm;
    struct Interpreter* _Nonnull    interpreter;
    struct Script* _Nonnull         script;         // Retained. 'expr' belongs to it
    struct Expression* _Nonnull     expr;
    int                             ownerMonitor;   // Tell the owner here that the job is done
    atomic_int                      isDone;
    int                             err;            // Only valid if the job is done. The exception is in the VM
    int                             number;         // Identifies a job of the prompt. 0 for all other jobs
} Job;


// The jobs that were started in a scope, in the order in which they were started
typedef struct JobScope {
    struct JobScope* _Nullable  parent;
    Job* _Nullable              jobs;
    int                         tryCount;       // > 0 inside of a 'try' in this scope
    bool                        isPrompt;       // Scope of an interactive shell. A job that fails doesn't affect the others. The user is told when a job starts and ends
} JobScope;


extern void JobScope_Init(JobScope* _Nonnull self, JobScope* _Nullable parent);

// Starts 'expr', which belongs to 'script'. 'vm' is the VM that runs the scope. Waits until one
// of the jobs of the scope is done if there are already too many jobs.
extern int JobScope_StartJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, struct Script* _Nonnull script, struct Expression* _Nonnull expr);

// Removes all jobs that are done and have not failed.
extern void JobScope_RemoveSucceeded(JobScope* _Nonnull self);

// Removes the first job that has failed, moves its exception to 'vm' and returns its error.
// Returns 0 if there is no such job.
extern int JobScope_TakeFailure(JobScope* _Nonnull self, struct VM* _Nonnull vm);

// Waits until all jobs are done. Returns early with an error if one of them has failed or if
// 'vm' was interrupted.
extern int JobScope_Wait(JobScope* _Nonnull self, struct VM* _Nonnull vm);

// Stops all jobs and removes them. Their errors are ignored.
extern void JobScope_StopAll(JobScope* _Nonnull self, struct VM* _Nonnull vm);


//
// The functions below are meant for the scope of the prompt. A job stays in the scope until
// JobScope_ReportEnded() has told the user about its end.
//

// Prints a line for every job that has ended and removes it.
extern void JobScope_ReportEnded(JobScope* _Nonnull self);

// Returns NULL if there is no such job.
extern Job* _Nullable JobScope_GetJob(JobScope* _Nonnull self, int number);

// Returns the state of the job as a word: running, done, failed or stopped.
extern const char* _Nonnull Job_GetStateName(Job* _Nonnull self);

// Waits until 'job' has ended. NULL means all jobs. Returns early if 'vm' was interrupted.
extern void JobScope_WaitForJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nullable job);

// Stops 'job' and waits until it has ended.
extern void JobScope_StopJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nonnull job);

#endif  /* Job_h */
