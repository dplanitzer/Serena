// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <__stdlib.h>
#include <serena/proc_event.h>

mtx_t                       __gSigLock;
__sighandler_t volatile     __gSigHandler[__SIG_COUNT];
bool                        __gSigMonitored[__SIG_COUNT];
int                         __gSigMonitor = -1;
vcpu_t _Nullable            __gSigVcpu;
bool                        __gHasExcptHandler;
excpt_handler_t             __gPrevExcptHandler;


void __signal_init(void)
{
    mtx_init(&__gSigLock, mtx_plain);
}

bool __sig_isvalid(int sig)
{
    switch (sig) {
        case SIGINT:
        case SIGILL:
        case SIGABRT:
        case SIGFPE:
        case SIGSEGV:
        case SIGTERM:
            return true;

        default:
            return false;
    }
}

int __sig_proc_event(int sig)
{
    switch (sig) {
        case SIGINT:    return PROC_EVT_INTERRUPT;
        case SIGTERM:   return PROC_EVT_QUIT;
        default:        return 0;
    }
}
