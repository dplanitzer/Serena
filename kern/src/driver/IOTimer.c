// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IOTimer.h"
#include "IOLib.h"
#include <ext/queue.h>
#include <hal/clock.h>
#include <kern/kalloc.h>
#include <sched/cnd.h>
#include <sched/mtx.h>


typedef struct IOTimer {
    deque_node_t            qe;             // g_queue. Must be first
    nanotime_t              deadline;
    IOTimerFunc _Nonnull    func;           // Constant
    void* _Nullable         context;        // Constant
    bool                    isScheduled;    // Is in g_queue
} IOTimer;


static mtx_t                    g_mtx;
static cnd_t                    g_queue_cnd;    // The first timer in the queue has changed
static cnd_t                    g_done_cnd;     // A callback has returned
static deque_t/*<IOTimer>*/     g_queue;        // Scheduled timers. Earliest deadline first
static IOTimerRef _Nullable     g_executing;    // The timer whose callback is executing right now


static void _timer_loop(void* _Nullable ctx)
{
    nanotime_t now;

    mtx_lock(&g_mtx);
    for (;;) {
        IOTimerRef timer = (IOTimerRef)g_queue.first;

        if (timer == NULL) {
            cnd_wait(&g_queue_cnd, &g_mtx);
            continue;
        }

        clock_gettime(g_mono_clock, &now);
        if (nanotime_lt(&now, &timer->deadline)) {
            const nanotime_t deadline = timer->deadline;

            // The queue may be different after the wait
            cnd_timedwait(&g_queue_cnd, &g_mtx, &deadline);
            continue;
        }


        deque_remove(&g_queue, &timer->qe);
        timer->isScheduled = false;
        g_executing = timer;
        mtx_unlock(&g_mtx);

        timer->func(timer->context);

        mtx_lock(&g_mtx);
        g_executing = NULL;
        cnd_broadcast(&g_done_cnd);
    }
}

errno_t IOTimer_StartService(void)
{
    decl_try_err();
    vcpu_t vp;

    mtx_init(&g_mtx);
    cnd_init(&g_queue_cnd);
    cnd_init(&g_done_cnd);
    g_queue = DEQUE_INIT;
    g_executing = NULL;

    try(IOAcquireVirtualProcessor(_timer_loop, NULL, VCPU_QOS_REALTIME, VCPU_PRI_NORMAL, &vp));
    IOResumeVirtualProcessor(vp);

catch:
    return err;
}


errno_t IOTimer_Create(IOTimerFunc _Nonnull func, void* _Nullable context, IOTimerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IOTimerRef self = NULL;

    err = kalloc_cleared(sizeof(IOTimer), (void**)&self);
    if (err == EOK) {
        self->func = func;
        self->context = context;
    }

    *pOutSelf = self;
    return err;
}

void IOTimer_Destroy(IOTimerRef _Nullable self)
{
    if (self) {
        (void)IOTimer_Cancel(self);
        kfree(self);
    }
}

void IOTimer_Schedule(IOTimerRef _Nonnull self, const nanotime_t* _Nonnull deadline)
{
    mtx_lock(&g_mtx);

    if (self->isScheduled) {
        deque_remove(&g_queue, &self->qe);
    }
    self->deadline = *deadline;
    self->isScheduled = true;


    // Goes behind those timers that have the same deadline
    IOTimerRef prev = (IOTimerRef)g_queue.last;
    while (prev && nanotime_lt(&self->deadline, &prev->deadline)) {
        prev = (IOTimerRef)prev->qe.prev;
    }

    if (prev) {
        deque_insert(&g_queue, &self->qe, &prev->qe);
    }
    else {
        deque_add_first(&g_queue, &self->qe);
        cnd_signal(&g_queue_cnd);
    }

    mtx_unlock(&g_mtx);
}

bool IOTimer_Cancel(IOTimerRef _Nonnull self)
{
    bool wasScheduled = false;

    mtx_lock(&g_mtx);
    for (;;) {
        // The callback may have scheduled the timer again
        if (self->isScheduled) {
            deque_remove(&g_queue, &self->qe);
            self->isScheduled = false;
            wasScheduled = true;
        }

        if (g_executing != self) {
            break;
        }
        cnd_wait(&g_done_cnd, &g_mtx);
    }
    mtx_unlock(&g_mtx);

    return wasScheduled;
}
