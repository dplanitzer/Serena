//
//  sched_win32.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#if defined(_WIN32) || defined(_WIN64)

#include <sched/mtx.h>

void mtx_init(mtx_t* self)
{
    InitializeSRWLock(self);
}   

void mtx_deinit(mtx_t* self)
{
}

void mtx_lock(mtx_t* self)
{
    AcquireSRWLockExclusive(self);
}

void mtx_unlock(mtx_t* self)
{
    ReleaseSRWLockExclusive(self);
}


////////////////////////////////////////////////////////////////////////////////

#include <sched/cnd.h>
#include <time.h>

void cnd_init(cnd_t* pCondVar)
{
    InitializeConditionVariable(pCondVar);
}

void cnd_deinit(cnd_t* pCondVar)
{
}

void cnd_signal(cnd_t* pCondVar)
{
    WakeConditionVariable(pCondVar);
}

void cnd_broadcast(cnd_t* pCondVar)
{
    WakeAllConditionVariable(pCondVar);
}

// Returns the errno that corresponds to a failed SleepConditionVariableSRW() call
static errno_t cnd_sleep_error(void)
{
    return (GetLastError() == ERROR_TIMEOUT) ? ETIMEDOUT : EINVAL;
}

// Returns the number of milliseconds from now until the absolute (UTC) time
// 'deadline'. Like pthread_cond_timedwait(), the deadline is a CLOCK_REALTIME
// time. Returns INFINITE if the deadline is too far in the future to express.
static DWORD ms_until(const nanotime_t* _Nonnull deadline)
{
    struct timespec now;

    timespec_get(&now, TIME_UTC);

    const long long ms = (long long)(deadline->tv_sec - now.tv_sec) * 1000ll
                       + (long long)(deadline->tv_nsec - now.tv_nsec) / 1000000ll;

    if (ms <= 0ll) {
        return 0;
    }
    if (ms >= (long long)INFINITE) {
        return INFINITE;
    }
    return (DWORD)ms;
}

errno_t cnd_wait(cnd_t* pCondVar, mtx_t* mtx)
{
    return (SleepConditionVariableSRW(pCondVar, mtx, INFINITE, 0) != 0) ? EOK : cnd_sleep_error();
}

errno_t cnd_timedwait(cnd_t* pCondVar, mtx_t* mtx, const nanotime_t* _Nonnull deadline)
{
    return (SleepConditionVariableSRW(pCondVar, mtx, ms_until(deadline), 0) != 0) ? EOK : cnd_sleep_error();
}


////////////////////////////////////////////////////////////////////////////////

#include <sched/rwmtx.h>

void rwmtx_init(rwmtx_t* self)
{
    InitializeSRWLock(&self->lock);
    self->state = _RWMTX_UNLOCKED;
    self->readers = 0;
}

void rwmtx_deinit(rwmtx_t* self)
{
}

errno_t rwmtx_rdlock(rwmtx_t* self)
{
    AcquireSRWLockShared(&self->lock);
    InterlockedIncrement(&self->readers);
    return EOK;
}

errno_t rwmtx_wrlock(rwmtx_t* self)
{
    AcquireSRWLockExclusive(&self->lock);
    self->state = _RWMTX_LOCKED_EXCLUSIVE;
    return EOK;
}

errno_t rwmtx_unlock(rwmtx_t* self)
{
    // A writer excludes readers and the other way around, so only one of the
    // two can be true while the lock is held
    if (self->state == _RWMTX_LOCKED_EXCLUSIVE) {
        self->state = _RWMTX_UNLOCKED;
        ReleaseSRWLockExclusive(&self->lock);
    }
    else if (self->readers > 0) {
        InterlockedDecrement(&self->readers);
        ReleaseSRWLockShared(&self->lock);
    }
    else {
        return EPERM;
    }

    return EOK;
}

#endif /* _WIN32 */
