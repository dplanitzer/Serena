//
//  hd_sched_win32.c
//  diskimage
//
//  Created by Dietmar Planitzer on 3/10/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#if defined(_WIN32) || defined(_WIN64)

#include "hd_sched.h"
#include <errno.h>
#include <time.h>
#include <windows.h>

// A reader/writer lock. SRW locks don't remember how they were acquired, so
// the lock keeps track of it to release it the right way
typedef struct win32_rwmtx {
    SRWLOCK         lock;
    int             isExclusive;    // a writer holds the lock
    volatile LONG   readers;        // number of readers holding the lock
} win32_rwmtx_t;

// Compile-time checks that the host types fit into the opaque storage (an
// array with a negative size fails to compile)
typedef char hd_check_mtx_size[(sizeof(SRWLOCK) <= sizeof(hd_lock_storage_t)) ? 1 : -1];
typedef char hd_check_cnd_size[(sizeof(CONDITION_VARIABLE) <= sizeof(hd_lock_storage_t)) ? 1 : -1];
typedef char hd_check_rwmtx_size[(sizeof(win32_rwmtx_t) <= sizeof(hd_lock_storage_t)) ? 1 : -1];

#define MTX(__self)     ((SRWLOCK*)(void*)&(__self)->storage)
#define CND(__self)     ((CONDITION_VARIABLE*)(void*)&(__self)->storage)
#define RWMTX(__self)   ((win32_rwmtx_t*)(void*)&(__self)->storage)


void hd_mtx_init(hd_mtx_t* self)
{
    InitializeSRWLock(MTX(self));
}

void hd_mtx_deinit(hd_mtx_t* self)
{
}

void hd_mtx_lock(hd_mtx_t* self)
{
    AcquireSRWLockExclusive(MTX(self));
}

void hd_mtx_unlock(hd_mtx_t* self)
{
    ReleaseSRWLockExclusive(MTX(self));
}


////////////////////////////////////////////////////////////////////////////////

// Returns the errno that corresponds to a failed SleepConditionVariableSRW() call
static int cnd_sleep_error(void)
{
    return (GetLastError() == ERROR_TIMEOUT) ? ETIMEDOUT : EINVAL;
}

// Returns the number of milliseconds from now until the absolute UTC time
// 'sec'/'nsec'. Like pthread_cond_timedwait(), the deadline is a
// CLOCK_REALTIME time. Returns INFINITE if the deadline is too far in the
// future to express.
static DWORD ms_until(long long sec, long nsec)
{
    struct timespec now;

    timespec_get(&now, TIME_UTC);

    const long long ms = (sec - (long long)now.tv_sec) * 1000ll
                       + ((long long)nsec - (long long)now.tv_nsec) / 1000000ll;

    if (ms <= 0ll) {
        return 0;
    }
    if (ms >= (long long)INFINITE) {
        return INFINITE;
    }
    return (DWORD)ms;
}

void hd_cnd_init(hd_cnd_t* self)
{
    InitializeConditionVariable(CND(self));
}

void hd_cnd_deinit(hd_cnd_t* self)
{
}

void hd_cnd_signal(hd_cnd_t* self)
{
    WakeConditionVariable(CND(self));
}

void hd_cnd_broadcast(hd_cnd_t* self)
{
    WakeAllConditionVariable(CND(self));
}

int hd_cnd_wait(hd_cnd_t* self, hd_mtx_t* mtx)
{
    return (SleepConditionVariableSRW(CND(self), MTX(mtx), INFINITE, 0) != 0) ? 0 : cnd_sleep_error();
}

int hd_cnd_timedwait(hd_cnd_t* self, hd_mtx_t* mtx, long long sec, long nsec)
{
    return (SleepConditionVariableSRW(CND(self), MTX(mtx), ms_until(sec, nsec), 0) != 0) ? 0 : cnd_sleep_error();
}


////////////////////////////////////////////////////////////////////////////////

void hd_rwmtx_init(hd_rwmtx_t* self)
{
    win32_rwmtx_t* rw = RWMTX(self);

    InitializeSRWLock(&rw->lock);
    rw->isExclusive = 0;
    rw->readers = 0;
}

void hd_rwmtx_deinit(hd_rwmtx_t* self)
{
}

int hd_rwmtx_rdlock(hd_rwmtx_t* self)
{
    win32_rwmtx_t* rw = RWMTX(self);

    AcquireSRWLockShared(&rw->lock);
    InterlockedIncrement(&rw->readers);
    return 0;
}

int hd_rwmtx_wrlock(hd_rwmtx_t* self)
{
    win32_rwmtx_t* rw = RWMTX(self);

    AcquireSRWLockExclusive(&rw->lock);
    rw->isExclusive = 1;
    return 0;
}

int hd_rwmtx_unlock(hd_rwmtx_t* self)
{
    win32_rwmtx_t* rw = RWMTX(self);

    // A writer excludes readers and the other way around, so only one of the
    // two can be true while the lock is held
    if (rw->isExclusive) {
        rw->isExclusive = 0;
        ReleaseSRWLockExclusive(&rw->lock);
    }
    else if (rw->readers > 0) {
        InterlockedDecrement(&rw->readers);
        ReleaseSRWLockShared(&rw->lock);
    }
    else {
        return EPERM;
    }

    return 0;
}

#endif /* _WIN32 */
