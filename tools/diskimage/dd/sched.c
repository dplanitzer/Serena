//
//  sched.c
//  diskimage
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

// The kernel's lock API (<sched/mtx.h>, <sched/cnd.h>, <sched/rwmtx.h>) on top
// of the host locks in the hd package (hd/hd_sched_posix.c, hd/hd_sched_win32.c)

#include <sched/mtx.h>
#include <sched/cnd.h>
#include <sched/rwmtx.h>


void mtx_init(mtx_t* self)
{
    hd_mtx_init(self);
}

void mtx_deinit(mtx_t* self)
{
    hd_mtx_deinit(self);
}

void mtx_lock(mtx_t* self)
{
    hd_mtx_lock(self);
}

void mtx_unlock(mtx_t* self)
{
    hd_mtx_unlock(self);
}


////////////////////////////////////////////////////////////////////////////////

void cnd_init(cnd_t* pCondVar)
{
    hd_cnd_init(pCondVar);
}

void cnd_deinit(cnd_t* pCondVar)
{
    hd_cnd_deinit(pCondVar);
}

void cnd_signal(cnd_t* pCondVar)
{
    hd_cnd_signal(pCondVar);
}

void cnd_broadcast(cnd_t* pCondVar)
{
    hd_cnd_broadcast(pCondVar);
}

errno_t cnd_wait(cnd_t* pCondVar, mtx_t* mtx)
{
    return hd_cnd_wait(pCondVar, mtx);
}

errno_t cnd_timedwait(cnd_t* pCondVar, mtx_t* mtx, const nanotime_t* _Nonnull deadline)
{
    return hd_cnd_timedwait(pCondVar, mtx, (long long)deadline->tv_sec, deadline->tv_nsec);
}


////////////////////////////////////////////////////////////////////////////////

void rwmtx_init(rwmtx_t* self)
{
    hd_rwmtx_init(self);
}

void rwmtx_deinit(rwmtx_t* self)
{
    hd_rwmtx_deinit(self);
}

errno_t rwmtx_rdlock(rwmtx_t* self)
{
    return hd_rwmtx_rdlock(self);
}

errno_t rwmtx_wrlock(rwmtx_t* self)
{
    return hd_rwmtx_wrlock(self);
}

errno_t rwmtx_unlock(rwmtx_t* self)
{
    return hd_rwmtx_unlock(self);
}
