// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <signal.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <serena/evm.h>
#include <serena/exception.h>
#include <serena/mtx.h>
#include <serena/proc_event.h>
#include <serena/process.h>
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

static void __sig_deliver(int event)
{
    const int sig = (event == PROC_EVT_INTERRUPT) ? SIGINT : SIGTERM;
    const __sighandler_t func = __gSigHandler[sig];

    if (func == SIG_DFL) {
        // The handler was reset to SIG_DFL while the event was in flight. The
        // registration is gone by now. Re-send the event to trigger the
        // default action.
        proc_sendevent(PROC_TARGET_PROCESS, PROC_SELF, event);
    }
    else if (func != SIG_IGN) {
        func(sig);
    }
}

static int __sig_update_monitor(int op, int event)
{
    evm_change_t chg;

    memset(&chg, 0, sizeof(chg));
    chg.op = op;
    chg.type = EVM_SRC_PROC;
    chg.id = event;

    return (evm_update(__gSigMonitor, &chg, 1) == 1) ? 0 : -1;
}

// The signal vcpu waits for the registered process events and invokes the
// corresponding C signal handlers.
static void __sig_vcpu_run(void* _Nullable arg)
{
    evm_event_t evt;

    for (;;) {
        if (evm_wait(__gSigMonitor, &evt, 1, 0, NULL, 0, NULL) != 1) {
            if (errno == EBADF) {
                // The application has closed a descriptor that it doesn't own
                return;
            }
            continue;
        }

        __sig_deliver(evt.id);

        // An event that has arrived while the handler was running is delivered now.
        // This fails if the handler was reset to SIG_DFL. This is fine
        (void)__sig_update_monitor(EVM_OP_ENABLE, evt.id);
    }
}

// Expects the lock to be held
static int __sig_monitor(int sig, bool doMonitor)
{
    if (__gSigMonitored[sig] == doMonitor) {
        return 0;
    }

    if (doMonitor) {
        if (__gSigMonitor == -1) {
            __gSigMonitor = evm_create(0);
            if (__gSigMonitor == -1) {
                return -1;
            }
        }

        if (__gSigVcpu == NULL) {
            vcpu_attr_t attr;

            vcpu_attr_init(&attr);
            __gSigVcpu = vcpu_acquire(__sig_vcpu_run, NULL, &attr);
            vcpu_attr_destroy(&attr);
            if (__gSigVcpu == NULL) {
                return -1;
            }
        }
    }

    if (__sig_update_monitor((doMonitor) ? EVM_OP_ADD : EVM_OP_REMOVE, __sig_proc_event(sig)) != 0) {
        return -1;
    }

    __gSigMonitored[sig] = doMonitor;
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

    if (__sig_proc_event(sig) > 0) {
        if (func != SIG_DFL) {
            // Set the handler first so that the signal vcpu sees it as soon as
            // the event is registered
            __gSigHandler[sig] = func;
            r = __sig_monitor(sig, true);
            if (r != 0) {
                __gSigHandler[sig] = oldFunc;
            }
        }
        else {
            r = __sig_monitor(sig, false);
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
