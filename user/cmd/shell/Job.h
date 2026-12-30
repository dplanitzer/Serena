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
struct Stream;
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
    struct Stream* _Nullable        stream;         // The user has turned this command into a job with Ctrl-Z. The job only waits for it. The vcpu of the job owns the stream
    bool                            isNewlySuspended; // The commands were suspended by Ctrl-Z or by the terminal and the user wasn't told about it yet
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

// Marks the jobs as running whose external commands were resumed by somebody else, and marks the
// jobs as suspended whose external commands were suspended by somebody else. E.g. by
// the terminal because they have tried to read from it.
extern void JobScope_UpdateStates(JobScope* _Nonnull self);

// Prints a line for every job that has ended and removes it. Also tells the user about jobs
// that were created with Ctrl-Z or that the terminal has suspended.
extern void JobScope_ReportEnded(JobScope* _Nonnull self);

// Returns NULL if there is no such job.
extern Job* _Nullable JobScope_GetJob(JobScope* _Nonnull self, int number);

// Turns 'stream' into a suspended job and takes ownership of it. This is an external command that
// the user has suspended with Ctrl-Z while it was executing 'expr'. Nobody else may have a reference to the stream.
// The caller still owns the stream if this returns an error.
extern int JobScope_AdoptCommand(JobScope* _Nonnull self, struct VM* _Nonnull vm, struct Script* _Nonnull script, struct Expression* _Nonnull expr, struct Stream* _Nonnull stream);

extern bool Job_IsSuspended(Job* _Nonnull self);

// Gives the terminal to the external commands of 'job', lets them continue if they are suspended and
// waits until the job has ended. The job is removed in this case and the function returns its
// error as if the caller had executed the command itself. The job is suspended again and the
// function returns 0 if the user presses Ctrl-Z.
extern int JobScope_RunInForeground(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nonnull job);

// Suspends the external commands of a job or resumes them.
extern void Job_SetSuspended(Job* _Nonnull self, bool isSuspended);

// Returns the state of the job as a word: running, suspended, done, failed or stopped.
extern const char* _Nonnull Job_GetStateName(Job* _Nonnull self);

// Waits until 'job' has ended. NULL means all jobs that are not
// suspended. Returns early if 'vm' was interrupted or if 'job' is suspended.
extern void JobScope_WaitForJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nullable job);

// Stops 'job' and waits until it has ended.
extern void JobScope_StopJob(JobScope* _Nonnull self, struct VM* _Nonnull vm, Job* _Nonnull job);

#endif  /* Job_h */
