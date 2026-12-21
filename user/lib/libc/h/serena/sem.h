//
//  sem.h
//  libc
//
//  Created by Dietmar Planitzer on 3/21/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _SERENA_SEM_H
#define _SERENA_SEM_H 1

#include <_cmndef.h>
#include <errno.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>

__CPP_BEGIN

// Error reporting: all semaphore functions return 0 on success and an
// error number (EXXX constant from <errno.h>) on failure, like the POSIX pthread
// functions do. They do not return -1 and they do not report their errors
// through errno.
// Note that this is different from the POSIX sem_xxx() functions, which return -1
// and set errno.

typedef struct sem {
    volatile atomic_int value;
    int                 reserved[3];
} sem_t;


// Initializes a semaphore object with the given number of permits. Returns 0 on
// success and an error number otherwise.
extern int sem_init(sem_t* _Nonnull sema, int value);

// Deinitializes the given semaphore.
extern void sem_destroy(sem_t* _Nonnull sema);


// Relinquishes a permit to the semaphore. Returns 0 on success and an error
// number otherwise.
// @Concurrency: Safe
extern int sem_post(sem_t* _Nonnull sema);

// Blocks the caller until one permit has been successfully acquired. Returns 0
// on success and an error number otherwise.
// @Concurrency: Safe
extern int sem_wait(sem_t* _Nonnull sema);

// Like sem_wait() but allows the specification of a timeout value. 'wtp' is
// an absolute point in time if 'flags' includes TIMER_ABSTIME and a duration
// relative to the current time otherwise. Returns 0 on success, ETIMEDOUT on a
// timeout and some other error number if the wait failed for another reason.
// @Concurrency: Safe
extern int sem_timedwait(sem_t* _Nonnull self, int flags, const nanotime_t* _Nonnull wtp);

// Attempts to acquire one permit without blocking. Returns 0 on success and
// EAGAIN if no permit is available.
// @Concurrency: Safe
extern int sem_trywait(sem_t* _Nonnull sema);

__CPP_END

#endif /* _SERENA_SEM_H */
