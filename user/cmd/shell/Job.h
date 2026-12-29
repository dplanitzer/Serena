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
} Job;


// The jobs that were started in a scope, in the order in which they were started
typedef struct JobScope {
    struct JobScope* _Nullable  parent;
    Job* _Nullable              jobs;
    int                         tryCount;       // > 0 inside of a 'try' in this scope
    bool                        isPrompt;       // Scope of an interactive shell. A job that fails doesn't affect the others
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

#endif  /* Job_h */
