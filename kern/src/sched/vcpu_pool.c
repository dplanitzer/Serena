//
//  vcpu_pool.c
//  kernel
//
//  Created by Dietmar Planitzer on 4/14/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include "vcpu_pool.h"
#include <assert.h>
#include <kern/kalloc.h>
#include <sched/vcpu.h>

#define LOW_WATER_MARK      30  /* how many vcpus to keep in the pool */
#define REAPING_THRESHOLD   33  /* when the reaper should be kicked off */
#define HIGH_WATER_MARK     36  /* when reaping should be expedited */

vcpu_pool_t g_vcpu_pool;


errno_t vcpu_pool_create(vcpu_pool_t _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    vcpu_pool_t self;
    
    try(kalloc_cleared(sizeof(struct vcpu_pool), (void**) &self));
    mtx_init(&self->mtx);
    cnd_init(&self->cnd);
    
    self->reaper_bkg_policy.version = sizeof(vcpu_policy_t);
    self->reaper_bkg_policy.qos.grade = VCPU_QOS_BACKGROUND;
    self->reaper_bkg_policy.qos.priority = VCPU_PRI_LOWEST + 1;

    self->reaper_urg_policy.version = sizeof(vcpu_policy_t);
    self->reaper_urg_policy.qos.grade = VCPU_QOS_URGENT;
    self->reaper_urg_policy.qos.priority = VCPU_PRI_HIGHEST;

catch:
    *pOutSelf = self;
    return err;
}

vcpu_t _Nullable vcpu_pool_checkout(vcpu_pool_t _Nonnull self)
{
    vcpu_t vp = NULL;

    mtx_lock(&self->mtx);
    if (!deque_empty(&self->q)) {
        vp = vcpu_from_owner_qe(deque_remove_first(&self->q));
        self->count--;
    }
    mtx_unlock(&self->mtx);


    // Create a new vcpu if we were not able to reuse a cached one
    if (vp == NULL) {
        if (vcpu_create(&vp) != EOK) {
            return NULL;
        }
    }


    // Note that a vcpu freshly checked out from the pool may not have entered
    // the suspend state yet. Wait until it is actually suspended and before we
    // proceed with reconfiguring it. We only become the owner of the vcpu once
    // it has entered suspended state. Note that vcpu_await_suspension() returns
    // EBUSY right away while the vcpu hasn't called vcpu_suspend() on itself
    // yet. Yield to give it a chance to run, even if it has a lower priority
    // than us.
    while (vcpu_await_suspension(vp) != EOK) {
        vcpu_yield();
    }


    return vp;
}

void vcpu_pool_checkin(vcpu_pool_t _Nonnull self, vcpu_t _Nonnull vp)
{
    const bool isSelf = (vp == vcpu_current()) ? true : false;

    // A vcpu other than the caller must already be suspended (e.g. a vcpu that
    // was checked out but couldn't be set up). It must not be suspended a
    // second time because this would leave it with a suspension count of 2.
    assert(isSelf || vp->run_state == VCPU_STATE_SUSPENDED);

    mtx_lock(&self->mtx);
    deque_add_last(&self->q, &vp->owner_qe);
    self->count++;

    if (self->count > REAPING_THRESHOLD) {
        if (self->count > HIGH_WATER_MARK) {
            vcpu_set_policy(self->reaper_vcpu, &self->reaper_urg_policy);
        }
        cnd_signal(&self->cnd);
    }
    mtx_unlock(&self->mtx);


    if (isSelf) {
        try_bang(vcpu_suspend(vp));
        /* NOT REACHED */
    }
}

_Noreturn void vcpu_pool_reaper_main(vcpu_pool_t _Nonnull self)
{
    mtx_lock(&self->mtx);
    self->reaper_vcpu = vcpu_current();

    for (;;) {
        deque_for_each(&self->q, deque_node_t, it,
            if (self->count <= LOW_WATER_MARK) {
                break;
            }

            vcpu_t vp = vcpu_from_owner_qe(it);

            if (vp->run_state == VCPU_STATE_SUSPENDED) {
                deque_remove(&self->q, it);
                self->count--;

                vcpu_destroy(vp);
            }
        );


        // The reaper runs at Background QoS by default and is only pulled up
        // to Urgent QoS if too many vcpus have accumulated in the pool
        vcpu_set_policy(self->reaper_vcpu, &self->reaper_bkg_policy);


        // Sleep until we got something to do
        cnd_wait(&self->cnd, &self->mtx);
    }
    /* NOT REACHED */
}

size_t vcpu_pool_size(vcpu_pool_t _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t r = self->count;
    mtx_unlock(&self->mtx);
    return r;
}
