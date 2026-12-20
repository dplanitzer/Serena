//
//  rwmtx.h
//  kernel
//
//  Created by Dietmar Planitzer on 4/21/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _RWMTX_H
#define _RWMTX_H 1

#include <sched/cnd.h>
#include <sched/mtx.h>

#define _RWMTX_UNLOCKED         0
#define _RWMTX_LOCKED_SHARED    1
#define _RWMTX_LOCKED_EXCLUSIVE 2


// A shared-exclusive lock offers two modes of locking:
// - shared: multiple VPs may lock the lock in shared mode at the same time.
// - exclusive: at most one VP may hold the lock in exclusive mode.
// If a VP wants to take a shared-mode lock and the lock is currently in shared
// mode or unlocked then the lock request will be granted immediately. If however
// the lock is currently in exclusive mode then the lock requestor will have to
// wait until the lock owner unlocks the lock.
// If a VP wants to take an exclusive-mode lock and the lock is currently unlocked
// then the request will be granted immediately. If however the lock is currently
// in shared or exclusive mode then the requestor will have to wait until the
// single exclusive owner has unlocked the lock or all shared-mode lock owners
// have unlocked the lock.
//
// Note that waiting for a shared-exclusive lock is not interrupted by aborting
// signals (SIG_FORCE_QUIT).
//
// Note that a single shared or exclusive lock owner is allowed to take the lock
// multiple times (aka recursive locking). However the lock does not currently
// track the identity of shared-mode lock owners. So it's important to follow
// the locking protocol exactly to avoid problems.
typedef struct rwmtx_t {
    mtx_t       mtx;    // The management lock. Protects a very short code sequence
    cnd_t       cv;     // Lock waiters wait on this CV
    struct vcpu* _Nullable  exclusiveOwner; // VP that is holding the lock in exclusive-mode; NULL if unlocked or locked in shared-mode
    int32_t     ownerCount;             // Count of shared-mode lock owners or recursion count of the exclusive-mode lock owner
    int32_t     state;
} rwmtx_t;


// Initializes a new shared-exclusive lock.
extern void rwmtx_init(rwmtx_t* _Nonnull self);

// Deinitializes a lock.
extern void rwmtx_deinit(rwmtx_t* _Nonnull self);


// Blocks the caller until the lock can be taken successfully in shared mode. It
// is permissible for a virtual processor to take a shared lock multiple times.
extern errno_t rwmtx_rdlock(rwmtx_t* _Nonnull self);

// Blocks the caller until the lock can be taken successfully in exclusive mode.
// A virtual processor may take a lock exclusively multiple times.
extern errno_t rwmtx_wrlock(rwmtx_t* _Nonnull self);

// Unlocks the lock. Returns EPERM if the lock is not locked or if it is locked
// in exclusive mode by another virtual processor. Otherwise returns EOK.
extern errno_t rwmtx_unlock(rwmtx_t* _Nonnull self);

#endif /* _RWMTX_H */
