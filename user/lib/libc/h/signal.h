//
//  signal.h
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef _SIGNAL_H
#define _SIGNAL_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <kpi/_sig_atomic.h>

__CPP_BEGIN

// C signals on Serena:
// Serena signals are an IPC mechanism only and they never interrupt a vcpu or a
// system call. CPU exceptions are reported through the exception API in
// <serena/exception.h> instead. The C signals map to these mechanisms like this:
//
// SIGINT   Serena SIG_INTERRUPT signal
// SIGTERM  Serena SIG_QUIT signal
// SIGFPE   integer and floating point CPU exceptions (EXCPT_INT_xxx, EXCPT_FLT_xxx,
//          EXCPT_BOUNDS_EXCEEDED)
// SIGILL   illegal and privileged instruction CPU exceptions
// SIGSEGV  memory access CPU exceptions (EXCPT_ACCESS_VIOLATION,
//          EXCPT_PAGE_ERROR, EXCPT_xxx_MISALIGNED)
// SIGABRT  raised by abort()
//
// SIGINT/SIGTERM: setting a handler or SIG_IGN makes libc acquire a dedicated
// 'signal vcpu' the first time this is done. This vcpu receives the routed
// signal and calls the handler. Consequently a handler runs concurrently with
// the rest of the program on its own vcpu. It does not interrupt any other vcpu
// or system call. Handlers are executed one at a time. SIG_DFL removes the
// route and restores the default action (process termination).
//
// SIGFPE/SIGILL/SIGSEGV: setting a handler installs a process-wide exception
// handler with excpt_sethandler(EXCPT_FLAG_PROC, ...). The handler is invoked
// on the vcpu that triggered the exception. The process is terminated with an
// exception status if the handler returns; it should call exit() or _Exit() to
// terminate in a controlled way instead. SIG_IGN is treated like SIG_DFL.
// Limitation: signal() and excpt_sethandler(EXCPT_FLAG_PROC, ...) share the
// process-wide exception handler. A handler that was installed before the first
// signal() call is called for all exceptions that have no C signal handler.
// A handler that is installed after it replaces the C signal handling.
//
// Handlers are not reset to SIG_DFL when they are invoked.
//
// raise() invokes a handler synchronously on the calling vcpu. Default actions:
// SIGINT/SIGTERM send the corresponding Serena signal to the calling process
// (the process terminates asynchronously and raise() may return), SIGABRT and
// the CPU exception signals raise a matching CPU exception in the calling vcpu.

#define SIG_DFL ((void (*)(int))0)
#define SIG_ERR ((void (*)(int))-1)
#define SIG_IGN ((void (*)(int))1)

#define SIGINT  2
#define SIGILL  4
#define SIGABRT 6
#define SIGFPE  8
#define SIGSEGV 11
#define SIGTERM 15


extern void (* _Nullable signal(int sig, void (* _Nullable func)(int)))(int);
extern int raise(int sig);

__CPP_END

#endif /* _SIGNAL_H */
