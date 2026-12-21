//
//  serena/mtx.h
//  libc
//
//  Created by Dietmar Planitzer on 3/21/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _SERENA_MTX_H
#define _SERENA_MTX_H 1

#include <_cmndef.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>
#include <errno.h>

__CPP_BEGIN

// Error reporting: all mutex functions return 0 on success and an error number
// (EXXX constant from <errno.h>) on failure, like the POSIX pthread functions do.
// They do not return -1 and they do not report their errors through errno.

typedef struct mtx {
    volatile atomic_int state;
    int                 caps;
    int                 reserved[2];
} mtx_t;


// Mutex types
#define mtx_plain       0   /* basic mutex which supports mtx_lock() and mtx_trylock() */
#define mtx_timed       1   /* mutex which additionally supports mtx_timedlock() */
#define mtx_recursive   2   /* mutex which additionally supports recursion; (*) not yet supported */


// Initializes a mutex. Returns 0 on success and EINVAL if 'type' is not a
// supported mutex type.
extern int mtx_init(mtx_t* _Nonnull mutex, int type);

// Deinitializes the given mutex. Triggers undefined behavior if the mutex is
// currently locked.
extern void mtx_destroy(mtx_t* _Nonnull mutex);


// Attempts to acquire the given mutex without blocking. Returns 0 on success and
// EBUSY if the mutex is currently being held by some execution context.
// @Concurrency: Safe
extern int mtx_trylock(mtx_t* _Nonnull mutex);

// Blocks the caller until the mutex can be successfully taken. Returns 0 on
// success and an error number if the lock operation failed for some reason.
// @Concurrency: Safe
extern int mtx_lock(mtx_t* _Nonnull mutex);

// Blocks the caller until either the mutex can be successfully taken or a timeout
// has occurred. Returns 0 on success, ETIMEDOUT on a timeout and EINVAL if the
// mutex was not initialized with the mtx_timed type. The caller holds the mutex
// only if 0 is returned. 'wtp' is an absolute point in time if 'flags' includes
// TIMER_ABSTIME and a duration relative to the current time otherwise.
// @Concurrency: Safe
extern int mtx_timedlock(mtx_t* _Nonnull self, int flags, const nanotime_t* _Nonnull wtp);

// Unlocks the mutex. Returns 0 on success. Triggers undefined behavior if the
// caller does not hold the mutex.
// @Concurrency: Safe
extern int mtx_unlock(mtx_t* _Nonnull mutex);

__CPP_END

#endif /* _SERENA_MTX_H */
