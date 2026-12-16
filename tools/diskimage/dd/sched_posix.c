//
//  sched_posix.c
//  diskimage
//
//  Created by Dietmar Planitzer on 1/27/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#if defined(__unix__) || (defined(__APPLE__) && defined(__MACH__))

#include <sched/mtx.h>

void mtx_init(mtx_t* self)
{
    pthread_mutex_init(self, NULL);
}   

void mtx_deinit(mtx_t* self)
{
    pthread_mutex_destroy(self);
}

void mtx_lock(mtx_t* self)
{
    pthread_mutex_lock(self);
}

void mtx_unlock(mtx_t* self)
{
    pthread_mutex_unlock(self);
}


////////////////////////////////////////////////////////////////////////////////

#include <sched/cnd.h>

void cnd_init(cnd_t* pCondVar)
{
    pthread_cond_init(pCondVar, NULL);
}

void cnd_deinit(cnd_t* pCondVar)
{
    pthread_cond_destroy(pCondVar);
}

void cnd_signal(cnd_t* pCondVar)
{
    pthread_cond_signal(pCondVar);
}

void cnd_broadcast(cnd_t* pCondVar)
{
    pthread_cond_broadcast(pCondVar);
}

errno_t cnd_wait(cnd_t* pCondVar, mtx_t* mtx)
{
    // pthread functions return the error code; they don't set errno
    return pthread_cond_wait(pCondVar, mtx);
}

errno_t cnd_timedwait(cnd_t* pCondVar, mtx_t* mtx, const nanotime_t* _Nonnull deadline)
{
    // pthread functions return the error code; they don't set errno
    return pthread_cond_timedwait(pCondVar, mtx, (const struct timespec*)deadline);
}


////////////////////////////////////////////////////////////////////////////////

#include <sched/rwmtx.h>

void rwmtx_init(rwmtx_t* self)
{
    pthread_rwlock_init(self, NULL);
}

void rwmtx_deinit(rwmtx_t* self)
{
    pthread_rwlock_destroy(self);
}

errno_t rwmtx_rdlock(rwmtx_t* self)
{
    // pthread functions return the error code; they don't set errno
    return pthread_rwlock_rdlock(self);
}

errno_t rwmtx_wrlock(rwmtx_t* self)
{
    // pthread functions return the error code; they don't set errno
    return pthread_rwlock_wrlock(self);
}

errno_t rwmtx_unlock(rwmtx_t* self)
{
    // pthread functions return the error code; they don't set errno
    return pthread_rwlock_unlock(self);
}

#endif /* __APPLE__ */
