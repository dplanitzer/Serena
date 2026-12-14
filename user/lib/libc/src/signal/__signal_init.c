//
//  __signal_init.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <__stdlib.h>
#include <serena/signal.h>

mtx_t                       __gSigLock;
__sighandler_t volatile     __gSigHandler[__SIG_COUNT];
bool                        __gSigRouted[__SIG_COUNT];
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

int __sig_serena_signo(int sig)
{
    switch (sig) {
        case SIGINT:    return SIG_INTERRUPT;
        case SIGTERM:   return SIG_QUIT;
        default:        return 0;
    }
}
