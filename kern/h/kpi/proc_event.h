// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _KPI_PROC_EVENT_H
#define _KPI_PROC_EVENT_H 1

// A process event is a request from the terminal, systemd or another process. It is
// received through an event monitor. The default action is executed if no monitor in
// the process has registered the event.
#define PROC_EVT_INTERRUPT          1   /* User has pressed Ctrl-C. Default: terminate */
#define PROC_EVT_QUIT               2   /* Process should quit. Default: terminate */
#define PROC_EVT_STOP               3   /* User has pressed Ctrl-Z. Default: suspend */
#define PROC_EVT_CONTINUE           4   /* Process was resumed. Always resumes the process, even if the event is registered */
#define PROC_EVT_WIN_CHANGE         5   /* The size of the terminal screen has changed. Default: ignore */
#define PROC_EVT_CPU_LIMIT          6   /* Process has exceeded its CPU time limit. Default: terminate */
#define PROC_EVT_BKG_READ           7   /* Background process has tried to read from the terminal. Default: suspend */
#define PROC_EVT_BKG_WRITE          8   /* Background process has tried to write to the terminal. Default: suspend */
#define PROC_EVT_LOGOUT_REQUEST     9   /* XXX temporary: shell -> systemd. Default: ignore */
#define PROC_EVT_SHUTDOWN_REQUEST   10  /* XXX temporary: shell -> systemd. Default: ignore */

#define PROC_EVT_MIN    PROC_EVT_INTERRUPT
#define PROC_EVT_MAX    PROC_EVT_SHUTDOWN_REQUEST


// proc_sendevent() targets
#define PROC_TARGET_PROCESS     0   /* The process with the given pid */
#define PROC_TARGET_CHILDREN    1   /* All immediate children of the process with the given pid */
#define PROC_TARGET_PARENT      2   /* The parent of the calling process. The id is ignored */
#define PROC_TARGET_GROUP       3   /* All processes in the process group with the given id */
#define PROC_TARGET_SESSION     4   /* All processes in the session with the given id */

#endif /* _KPI_PROC_EVENT_H */
