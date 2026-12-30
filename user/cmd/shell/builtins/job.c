// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "Args.h"
#include "Interpreter.h"
#include "Job.h"
#include <limits.h>
#include <stdlib.h>
#include <ext/stdio.h>

#define ALL_JOBS    INT_MIN


enum {
    kJob_Foreground,
    kJob_List,
    kJob_Resume,
    kJob_Stop,
    kJob_Suspend,
    kJob_Wait
};

typedef struct args {
    int cmd;
    int number;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("job <command> [number]"),

    ARG_COMMAND("foreground", cmd, kJob_Foreground, "<number>", "Gives the terminal to a job and waits for it. This has to be an external command or a pipe of external commands."),
        ARG_REQUIRED_POSITIONAL_INT(number, "expected the number of a job"),

    ARG_COMMAND("list", cmd, kJob_List, "", "Prints the number, the state and the text of all jobs."),

    ARG_COMMAND("resume", cmd, kJob_Resume, "<number>", "Lets a suspended job continue in the background."),
        ARG_REQUIRED_POSITIONAL_INT(number, "expected the number of a job"),

    ARG_COMMAND("stop", cmd, kJob_Stop, "<number>", "Stops a job."),
        ARG_REQUIRED_POSITIONAL_INT(number, "expected the number of a job"),

    ARG_COMMAND("suspend", cmd, kJob_Suspend, "<number>", "Suspends a job. This has to be an external command or a pipe of external commands."),
        ARG_REQUIRED_POSITIONAL_INT(number, "expected the number of a job"),

    ARG_COMMAND("wait", cmd, kJob_Wait, "[number]", "Waits until a job or all jobs have ended."),
        ARG_POSITIONAL_INT(number)
);


static void list_jobs(VM* _Nonnull vm, const JobScope* _Nonnull scope)
{
    for (Job* job = scope->jobs; job; job = job->next) {
        fiprintf(vm->out, "%3d  %-9s  %s\n", job->number, Job_GetStateName(job), job->expr->text);
    }
}

// Marks the command as failed and returns false if the job does more than to execute external
// commands.
static bool check_external(Frame* _Nonnull f, InterpreterRef _Nonnull interpreter, const Job* _Nonnull job)
{
    if (job->stream || Interpreter_IsExternalCommand(interpreter, job->expr)) {
        return true;
    }

    Frame_SetError(f, "job %d is not an external command", job->number);
    return false;
}

// The jobs are the background commands that were started at the prompt. All others belong to a
// scope that takes care of them.
int cmd_job(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0, ALL_JOBS};

    if (!Frame_ParseArgs(vm, f, params, &args) || !Frame_CheckForeground(f, vm)) {
        return 0;
    }
    if (!vm->isInteractive) {
        // Waiting for nothing would be a nasty surprise
        Frame_SetError(f, "only works at the prompt");
        return 0;
    }

    InterpreterRef interpreter = vm->functionContext;
    JobScope* scope = interpreter->promptScope;
    Job* job = NULL;

    JobScope_UpdateStates(scope);

    if (args.number != ALL_JOBS) {
        job = JobScope_GetJob(scope, args.number);
        if (job == NULL) {
            Frame_SetError(f, "there is no job %d", args.number);
            return 0;
        }
    }

    switch (args.cmd) {
        case kJob_Foreground:
            if (check_external(f, interpreter, job)) {
                return JobScope_RunInForeground(scope, vm, job);
            }
            break;

        case kJob_List:
            list_jobs(vm, scope);
            break;

        case kJob_Resume:
            if (Job_IsSuspended(job)) {
                Job_SetSuspended(job, false);
            }
            else {
                Frame_SetError(f, "job %d is not suspended", args.number);
            }
            break;

        case kJob_Stop:
            JobScope_StopJob(scope, vm, job);
            break;

        case kJob_Suspend:
            if (check_external(f, interpreter, job)) {
                Job_SetSuspended(job, true);
            }
            break;

        case kJob_Wait:
            if (job && Job_IsSuspended(job)) {
                // We would wait forever
                Frame_SetError(f, "job %d is suspended", args.number);
            }
            else {
                JobScope_WaitForJob(scope, vm, job);
            }
            break;

        default:
            abort();
            break;
    }

    return 0;
}
