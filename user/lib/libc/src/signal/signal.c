// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <signal.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <ext/nanotime.h>
#include <serena/exception.h>
#include <serena/mtx.h>
#include <serena/signal.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include <__stdlib.h>

// Returns the C signal that corresponds to the CPU exception 'code'; 0 if there
// is none
static int __sig_from_excpt(int code)
{
    switch (code) {
        case EXCPT_ILLEGAL_INSTRUCTION:
        case EXCPT_PRIV_INSTRUCTION:
            return SIGILL;

        case EXCPT_BOUNDS_EXCEEDED:
        case EXCPT_INT_DIVIDE_BY_ZERO:
        case EXCPT_INT_OVERFLOW:
        case EXCPT_FLT_NAN:
        case EXCPT_FLT_OPERAND:
        case EXCPT_FLT_OVERFLOW:
        case EXCPT_FLT_UNDERFLOW:
        case EXCPT_FLT_DIVIDE_BY_ZERO:
        case EXCPT_FLT_INEXACT:
            return SIGFPE;

        case EXCPT_INSTRUCTION_MISALIGNED:
        case EXCPT_DATA_MISALIGNED:
        case EXCPT_PAGE_ERROR:
        case EXCPT_ACCESS_VIOLATION:
            return SIGSEGV;

        default:
            return 0;
    }
}


////////////////////////////////////////////////////////////////////////////////
// SIGINT, SIGTERM

static void __sig_deliver(int signo)
{
    const int sig = (signo == SIG_INTERRUPT) ? SIGINT : SIGTERM;
    const __sighandler_t func = __gSigHandler[sig];

    if (func == SIG_DFL) {
        // The handler was reset to SIG_DFL while the signal was in flight.
        // The route is gone by now. Re-send the signal to trigger the
        // default action.
        sig_send(SIG_TARGET_PROC, 0, signo);
    }
    else if (func != SIG_IGN) {
        func(sig);
    }
}

// The signal vcpu waits for the routed Serena signals and invokes the
// corresponding C signal handlers.
static void __sig_vcpu_run(void* _Nullable arg)
{
    sigset_t sigs;

    for (;;) {
        if (sig_wait(sig_bit(SIG_INTERRUPT) | sig_bit(SIG_QUIT), 0, &NANOTIME_INF, &sigs) != 0) {
            continue;
        }

        if ((sigs & sig_bit(SIG_QUIT)) != 0) {
            __sig_deliver(SIG_QUIT);
        }
        if ((sigs & sig_bit(SIG_INTERRUPT)) != 0) {
            __sig_deliver(SIG_INTERRUPT);
        }
    }
}

// Expects the lock to be held
static int __sig_setroute(int sig, bool doRoute)
{
    const int signo = __sig_serena_signo(sig);

    if (__gSigRouted[sig] == doRoute) {
        return 0;
    }

    if (doRoute) {
        if (__gSigVcpu == NULL) {
            vcpu_attr_t attr;

            vcpu_attr_init(&attr);
            __gSigVcpu = vcpu_acquire(__sig_vcpu_run, NULL, &attr);
            vcpu_attr_destroy(&attr);
            if (__gSigVcpu == NULL) {
                return -1;
            }
        }

        if (sig_route(SIG_ROUTE_ADD, signo, SIG_TARGET_VCPU, vcpu_id(__gSigVcpu)) != 0) {
            return -1;
        }
    }
    else {
        if (sig_route(SIG_ROUTE_DEL, signo, SIG_TARGET_VCPU, vcpu_id(__gSigVcpu)) != 0) {
            return -1;
        }
    }

    __gSigRouted[sig] = doRoute;
    return 0;
}


////////////////////////////////////////////////////////////////////////////////
// SIGFPE, SIGILL, SIGSEGV

static int __sig_excpt_handler(void* _Nullable arg, const excpt_info_t* _Nonnull ei)
{
    const int sig = __sig_from_excpt(ei->code);

    if (sig > 0) {
        const __sighandler_t func = __gSigHandler[sig];

        if (func != SIG_DFL && func != SIG_IGN) {
            func(sig);

            // Returning from a handler for a computational exception is
            // undefined in C. Continuing would re-execute the faulting
            // instruction. Terminate the process instead.
            return EXCPT_ABORT_EXECUTION;
        }
    }

    // No C handler for this exception: pass it on to the handler that was
    // installed before us (if any)
    if (__gPrevExcptHandler.func) {
        return __gPrevExcptHandler.func(__gPrevExcptHandler.arg, ei);
    }
    return EXCPT_ABORT_EXECUTION;
}

// Expects the lock to be held
static int __sig_install_excpt_handler(void)
{
    if (!__gHasExcptHandler) {
        excpt_handler_t h;

        h.func = __sig_excpt_handler;
        h.arg = NULL;

        if (excpt_sethandler(EXCPT_FLAG_PROC, &h, &__gPrevExcptHandler) != 0) {
            return -1;
        }
        __gHasExcptHandler = true;
    }

    return 0;
}


////////////////////////////////////////////////////////////////////////////////
// API

void (* _Nullable signal(int sig, void (* _Nullable func)(int)))(int)
{
    __sighandler_t oldFunc;
    int r = 0;

    if (!__sig_isvalid(sig) || func == SIG_ERR) {
        errno = EINVAL;
        return SIG_ERR;
    }


    mtx_lock(&__gSigLock);
    oldFunc = __gSigHandler[sig];

    if (__sig_serena_signo(sig) > 0) {
        if (func != SIG_DFL) {
            // Set the handler first so that the signal vcpu sees it as soon as
            // the route is in place
            __gSigHandler[sig] = func;
            r = __sig_setroute(sig, true);
            if (r != 0) {
                __gSigHandler[sig] = oldFunc;
            }
        }
        else {
            r = __sig_setroute(sig, false);
            if (r == 0) {
                __gSigHandler[sig] = func;
            }
        }
    }
    else {
        if (sig != SIGABRT && func != SIG_DFL && func != SIG_IGN) {
            r = __sig_install_excpt_handler();
        }
        if (r == 0) {
            __gSigHandler[sig] = func;
        }
    }
    mtx_unlock(&__gSigLock);

    return (r == 0) ? oldFunc : SIG_ERR;
}
