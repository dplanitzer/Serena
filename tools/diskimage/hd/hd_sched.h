//
//  hd_sched.h
//  diskimage
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef HD_SCHED_H
#define HD_SCHED_H

// Host locks and condition variables for the dd package.
//
// The dd package and the kernel sources it compiles must only see standard C
// declarations, but they embed the lock types in their own structures. So the
// types here are opaque storage of fixed size and alignment, and only the hd
// implementation (hd_sched_posix.c, hd_sched_win32.c) maps them to the host's
// lock types. The implementation checks at compile time that they fit.
//
// The dd package uses these through the bridge headers <sched/mtx.h>,
// <sched/cnd.h> and <sched/rwmtx.h>. This header uses plain C types only.

// Large enough for the lock types of all supported hosts (the biggest is the
// macOS pthread_rwlock_t with 200 bytes)
#define HD_LOCK_STORAGE_SIZE    256

typedef union hd_lock_storage {
    long long       align_ll;
    long double     align_ld;
    void*           align_ptr;
    unsigned char   bytes[HD_LOCK_STORAGE_SIZE];
} hd_lock_storage_t;

typedef struct hd_mtx {
    hd_lock_storage_t   storage;
} hd_mtx_t;

typedef struct hd_cnd {
    hd_lock_storage_t   storage;
} hd_cnd_t;

typedef struct hd_rwmtx {
    hd_lock_storage_t   storage;
} hd_rwmtx_t;


// Functions that can fail return 0 on success and an errno value otherwise.

extern void hd_mtx_init(hd_mtx_t* self);
extern void hd_mtx_deinit(hd_mtx_t* self);
extern void hd_mtx_lock(hd_mtx_t* self);
extern void hd_mtx_unlock(hd_mtx_t* self);

extern void hd_cnd_init(hd_cnd_t* self);
extern void hd_cnd_deinit(hd_cnd_t* self);
extern void hd_cnd_signal(hd_cnd_t* self);
extern void hd_cnd_broadcast(hd_cnd_t* self);
extern int hd_cnd_wait(hd_cnd_t* self, hd_mtx_t* mtx);

// 'sec' and 'nsec' are an absolute UTC (CLOCK_REALTIME) deadline. Returns
// ETIMEDOUT if the deadline passed.
extern int hd_cnd_timedwait(hd_cnd_t* self, hd_mtx_t* mtx, long long sec, long nsec);

extern void hd_rwmtx_init(hd_rwmtx_t* self);
extern void hd_rwmtx_deinit(hd_rwmtx_t* self);
extern int hd_rwmtx_rdlock(hd_rwmtx_t* self);
extern int hd_rwmtx_wrlock(hd_rwmtx_t* self);
extern int hd_rwmtx_unlock(hd_rwmtx_t* self);

#endif /* HD_SCHED_H */
