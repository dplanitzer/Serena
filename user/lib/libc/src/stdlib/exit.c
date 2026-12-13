//
//  exit.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include <stdbool.h>
#include <__stdlib.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/process.h>
#include <serena/vcpu.h>


// The vcpu that started the exit process. Protected by __gAtExitLock
static vcpu_t _Nullable __gExitingVcpu;


_Noreturn void exit(int status)
{
    const vcpu_t self = vcpu_self();

    // Disable the registration of any new atexit handlers.
    spin_lock(&__gAtExitLock);
    const bool isAlreadyExiting = __gIsExiting;
    const bool isNested = isAlreadyExiting && __gExitingVcpu == self;
    if (!isAlreadyExiting) {
        __gIsExiting = true;
        __gExitingVcpu = self;
    }
    spin_unlock(&__gAtExitLock);


    if (isAlreadyExiting && !isNested) {
        // Some other vcpu has already started the exit() process. Wait until
        // the process is shot down by the kernel.
        clock_sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &NANOTIME_INF);
        /* NOT REACHED */
    }


    // It's safe now to access the atexit table without holding the lock. An
    // atexit handler that calls exit() (isNested) continues with the remaining
    // handlers and the outer exit() call never resumes. The handler is removed
    // from the table before it is called so that it runs only once.
    while (__gAtExitFuncsCount > 0) {
        const at_exit_func_t f = __gAtExitFuncs[--__gAtExitFuncsCount];

        f();
    }


    // Flush all streams. The kernel closes all I/O channels when the process
    // terminates
    __stdio_exit();

    proc_exit(status);
}
