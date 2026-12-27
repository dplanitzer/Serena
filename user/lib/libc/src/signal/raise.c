// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <signal.h>
#include <errno.h>
#include <__stdlib.h>
#include <serena/exception.h>
#include <serena/proc_event.h>
#include <serena/process.h>

int raise(int sig)
{
    if (!__sig_isvalid(sig)) {
        errno = EINVAL;
        return -1;
    }

    const __sighandler_t func = __gSigHandler[sig];

    if (func == SIG_IGN) {
        return 0;
    }
    if (func != SIG_DFL) {
        func(sig);
        return 0;
    }


    // Default action
    switch (sig) {
        case SIGINT:
        case SIGTERM:
            return proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, __sig_proc_event(sig));

        case SIGABRT:
            excpt_raise(EXCPT_FORCED_ABORT, NULL);
            break;

        case SIGFPE:
            excpt_raise(EXCPT_FLT_OPERAND, NULL);
            break;

        case SIGILL:
            excpt_raise(EXCPT_ILLEGAL_INSTRUCTION, NULL);
            break;

        case SIGSEGV:
            excpt_raise(EXCPT_ACCESS_VIOLATION, NULL);
            break;
    }

    // An exception handler continued execution
    return 0;
}
