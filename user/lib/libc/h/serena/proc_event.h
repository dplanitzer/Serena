// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _SERENA_PROC_EVENT_H
#define _SERENA_PROC_EVENT_H 1

#include <_cmndef.h>
#include <kpi/proc_event.h>
#include <serena/types.h>

__CPP_BEGIN

// Sends the process event 'event' (PROC_EVT_XXX) to one or more processes. 'target'
// (PROC_TARGET_XXX) and 'id' select the receivers. Pass PROC_SELF as the id to select
// the calling process, its children, its process group or its session.
//
// A process receives events by registering them with an event monitor (EVM_SRC_PROC).
// Every monitor that has registered the event receives it. The default action of the
// event is executed if there is none. An event that hasn't been picked up yet isn't
// sent again.
//
// Returns 0 if at least one process has accepted the event and -1 with errno set
// otherwise. Fails with ESRCH if there is no such process, EPERM if the caller is
// neither root nor runs as the same user as the receiver and EINVAL if 'target' or
// 'event' isn't valid.
// @Concurrency: Safe
extern int proc_sendevent(int target, pid_t id, int event);

__CPP_END

#endif /* _SERENA_PROC_EVENT_H */
