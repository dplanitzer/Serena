//
//  serena/cnd.h
//  libc
//
//  Created by Dietmar Planitzer on 3/21/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _SERENA_CND_H
#define _SERENA_CND_H 1

#include <errno.h>
#include <ext/nanotime.h>
#include <serena/mtx.h>

__CPP_BEGIN

// Error reporting: all condition variable functions return 0 on success and an
// error number (EXXX constant from <errno.h>) on failure, like the POSIX pthread
// functions do. They do not return -1 and they do not report their errors
// through errno.

typedef struct cnd {
    volatile atomic_int seq;
    int                 reserved[3];
} cnd_t;


// Initializes a condition variable object. Returns 0 on success and an error
// number otherwise.
extern int cnd_init(cnd_t* _Nonnull cv);

// Deinitializes the given condition variable.
extern void cnd_destroy(cnd_t* _Nonnull cv);


// Signals the given condition variable. Signaling a condition variable will
// wake up one waiter. Returns 0 on success and an error number otherwise.
// @Concurrency: Safe
extern int cnd_signal(cnd_t* _Nonnull cv);

// Broadcasts the given condition variable. Broadcasting a condition variable
// will wake up all waiters. Returns 0 on success and an error number otherwise.
// @Concurrency: Safe
extern int cnd_broadcast(cnd_t* _Nonnull cv);

// Blocks the caller until the given condition variable has been signaled or
// broadcast. Atomically unlocks 'mutex' and enters the wait state. Acquires 
// 'mutex' after wakeup. Returns 0 on success and an error number otherwise.
// @Concurrency: Safe
extern int cnd_wait(cnd_t* _Nonnull cv, mtx_t* _Nullable mutex);

// Blocks the caller until the given condition variable has been signaled or
// broadcast. Atomically unlocks 'mutex' and enters the wait state. Acquires 
// 'mutex' after wakeup. 'wtp' may be a relative or absolute timeout value.
// Returns 0 on success, ETIMEDOUT if the condition variable isn't signaled before
// the point in time defined by 'wtp' and some other error number if the wait
// failed for another reason. The caller holds 'mutex' in all of these cases.
// @Concurrency: Safe
extern int cnd_timedwait(cnd_t* _Nonnull cv, mtx_t* _Nullable mutex, int flags, const nanotime_t* _Nonnull wtp);

__CPP_END

#endif /* _SERENA_CND_H */
