//
//  __stdlib.h
//  libc
//
//  Created by Dietmar Planitzer on 12/30/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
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
extern bool                         __gSigRouted[__SIG_COUNT];
extern vcpu_t _Nullable             __gSigVcpu;
extern bool                         __gHasExcptHandler;
extern excpt_handler_t              __gPrevExcptHandler;

// Returns the Serena signal that corresponds to the C signal 'sig'; 0 if 'sig'
// is not backed by a Serena signal
extern int __sig_serena_signo(int sig);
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
