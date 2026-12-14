//
//  raise.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <signal.h>
#include <errno.h>
#include <__stdlib.h>
#include <serena/exception.h>
#include <serena/signal.h>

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
            return (sig_send(SIG_TARGET_PROC, 0, __sig_serena_signo(sig)) == 0) ? 0 : -1;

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
