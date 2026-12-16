//
//  hd_sched_posix.c
//  diskimage
//
//  Created by Dietmar Planitzer on 1/27/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#if defined(__unix__) || (defined(__APPLE__) && defined(__MACH__))

#define _POSIX_C_SOURCE 200809L     /* glibc: pthread_rwlock_t with -std=c99 */

#include "hd_sched.h"
#include <pthread.h>
#include <time.h>

// Compile-time checks that the host types fit into the opaque storage (an
// array with a negative size fails to compile)
typedef char hd_check_mtx_size[(sizeof(pthread_mutex_t) <= sizeof(hd_lock_storage_t)) ? 1 : -1];
typedef char hd_check_cnd_size[(sizeof(pthread_cond_t) <= sizeof(hd_lock_storage_t)) ? 1 : -1];
typedef char hd_check_rwmtx_size[(sizeof(pthread_rwlock_t) <= sizeof(hd_lock_storage_t)) ? 1 : -1];

#define MTX(__self)     ((pthread_mutex_t*)(void*)&(__self)->storage)
#define CND(__self)     ((pthread_cond_t*)(void*)&(__self)->storage)
#define RWMTX(__self)   ((pthread_rwlock_t*)(void*)&(__self)->storage)


// Note that the pthread functions return the error code; they don't set errno.

void hd_mtx_init(hd_mtx_t* self)
{
    pthread_mutex_init(MTX(self), NULL);
}

void hd_mtx_deinit(hd_mtx_t* self)
{
    pthread_mutex_destroy(MTX(self));
}

void hd_mtx_lock(hd_mtx_t* self)
{
    pthread_mutex_lock(MTX(self));
}

void hd_mtx_unlock(hd_mtx_t* self)
{
    pthread_mutex_unlock(MTX(self));
}


////////////////////////////////////////////////////////////////////////////////

void hd_cnd_init(hd_cnd_t* self)
{
    pthread_cond_init(CND(self), NULL);
}

void hd_cnd_deinit(hd_cnd_t* self)
{
    pthread_cond_destroy(CND(self));
}

void hd_cnd_signal(hd_cnd_t* self)
{
    pthread_cond_signal(CND(self));
}

void hd_cnd_broadcast(hd_cnd_t* self)
{
    pthread_cond_broadcast(CND(self));
}

int hd_cnd_wait(hd_cnd_t* self, hd_mtx_t* mtx)
{
    return pthread_cond_wait(CND(self), MTX(mtx));
}

int hd_cnd_timedwait(hd_cnd_t* self, hd_mtx_t* mtx, long long sec, long nsec)
{
    struct timespec deadline;

    deadline.tv_sec = (time_t)sec;
    deadline.tv_nsec = nsec;

    return pthread_cond_timedwait(CND(self), MTX(mtx), &deadline);
}


////////////////////////////////////////////////////////////////////////////////

void hd_rwmtx_init(hd_rwmtx_t* self)
{
    pthread_rwlock_init(RWMTX(self), NULL);
}

void hd_rwmtx_deinit(hd_rwmtx_t* self)
{
    pthread_rwlock_destroy(RWMTX(self));
}

int hd_rwmtx_rdlock(hd_rwmtx_t* self)
{
    return pthread_rwlock_rdlock(RWMTX(self));
}

int hd_rwmtx_wrlock(hd_rwmtx_t* self)
{
    return pthread_rwlock_wrlock(RWMTX(self));
}

int hd_rwmtx_unlock(hd_rwmtx_t* self)
{
    return pthread_rwlock_unlock(RWMTX(self));
}

#endif /* __POSIX__ */
