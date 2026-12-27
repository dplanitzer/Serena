// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _KPI_PROC_WAITCHILD_H
#define _KPI_PROC_WAITCHILD_H 1

#include <_cmndef.h>
#include <stdint.h>
#include <kpi/process.h>
#include <kpi/types.h>

// proc_waitchild() state to wait for. This is one of the PROC_STATE_XXX constants
// from kpi/process.h or PROC_STATE_ANY
#define PROC_STATE_ANY      (-1)

// proc_waitchild() match type
#define PROC_CHILD_PID      0   /* Status of child process with pid */
#define PROC_CHILD_GROUP    1   /* Status of any member of the specified child process group */
#define PROC_CHILD_ANY      2   /* Status of any of the process' child processes */

// proc_waitchild() flags
#define PROC_WAIT_NONBLOCKING   1   /* Do not block waiting for a status change. Return EAGAIN if no status change found.*/

// Reason for a status change
#define PROC_REASON_EXITED      1
#define PROC_REASON_EXCEPTION   2
#define PROC_REASON_FORCED      3   /* proc_terminate(), proc_suspend() or proc_resume(). No extra information */
#define PROC_REASON_EVENT       4   /* Default action of a process event */


// State of a child process. This is the result of a proc_waitchild() call.
typedef struct proc_childstate {
    pid_t   pid;        // pid of the child process
    int     state;      // new process state (see PROC_STATE_XXX)
    int     reason;     // reason for state change
    union {
        int status;     // child process exit status
        int excptno;    // exception that caused the process to terminate
        int event;      // process event (PROC_EVT_XXX) that caused the state change
    }       u;
    intptr_t    reserved[5];
} proc_childstate_t;

#endif /* _KPI_PROC_WAITCHILD_H */
