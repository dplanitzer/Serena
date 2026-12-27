// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef ___STDLIB_H
#define ___STDLIB_H 1

#include <limits.h>
#include <signal.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <ext/math.h>
#include <kpi/exception.h>
#include <kpi/vcpu.h>
#include <serena/mtx.h>
#include <serena/process.h>
#include <serena/spinlock.h>

__CPP_BEGIN

typedef void (*at_exit_func_t)(void);


extern const proc_ctx_t* _Nonnull __gProcCtx;

extern spinlock_t               __gAtExitLock;
extern at_exit_func_t _Nullable __gAtExitFuncs[ATEXIT_MAX];
extern int                      __gAtExitFuncsCount;
extern volatile bool            __gIsExiting;


// signal() and raise()
typedef void (*__sighandler_t)(int);

#define __SIG_COUNT (SIGTERM + 1)

extern mtx_t                        __gSigLock;
extern __sighandler_t volatile      __gSigHandler[__SIG_COUNT];
extern bool                         __gSigMonitored[__SIG_COUNT];
extern int                          __gSigMonitor;
extern vcpu_t _Nullable             __gSigVcpu;
extern bool                         __gHasExcptHandler;
extern excpt_handler_t              __gPrevExcptHandler;

// Returns the process event that corresponds to the C signal 'sig'; 0 if 'sig'
// is not backed by a process event
extern int __sig_proc_event(int sig);
extern bool __sig_isvalid(int sig);



extern void __stdlibc_init(proc_ctx_t* _Nonnull argsp);
extern void __malloc_init(void);
extern void __locale_init(void);
extern void __proc_init(void);
extern void __stdio_init(void);
extern void __signal_init(void);
extern void __stdio_exit(void);
extern void __env_init(char ** initial_envp);


// environ
extern char* _Nullable __getenv(const char *_Nonnull name, size_t nMaxChars, ssize_t* _Nonnull idx);

__CPP_END

#endif /* ___STDLIB_H */
