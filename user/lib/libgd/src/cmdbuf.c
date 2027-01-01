// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/cmdbuf.h>
#include <errno.h>
#include <stdlib.h>


gd_cmdpool_t _Nullable gdCreateCommandBufferPool(gd_device_t _Nonnull device, size_t capacity, size_t byteSize, int flags)
{
    struct gd_device* dp = device;
    const int pool_d = fd_cntl(dp->fd, GDC_CREATE_CMDPOOL, capacity, byteSize, flags);

    if (pool_d < 0) {
        return NULL;
    }


    // The driver has validated 'capacity'. The objects are small. So allocate all of
    // them now
    struct gd_cmdpool* pp = calloc(1, sizeof(struct gd_cmdpool) + (capacity - 1) * sizeof(struct gd_cmdbuf));
    if (pp == NULL) {
        fd_cntl(dp->fd, GDC_DESTROY_CMDPOOL, pool_d);
        errno = ENOMEM;
        return NULL;
    }


    pp->dev_d = dp->fd;
    pp->pool_d = pool_d;
    // A copy may need one word more than the rectangle is wide
    pp->max_tile_words = dp->blit_cons.maxWidth - 1;
    pp->max_tile_height = dp->blit_cons.maxHeight;
    for (size_t i = 0; i < capacity; i++) {
        pp->cmdbuf[i].pool = pp;
        pp->cmdbuf[i].index = i;
    }

    return pp;
}

void gdDestroyCommandBufferPool(gd_cmdpool_t _Nullable pool)
{
    struct gd_cmdpool* pp = pool;

    if (pp) {
        fd_cntl(pp->dev_d, GDC_DESTROY_CMDPOOL, pp->pool_d);
        free(pp);
    }
}


gd_cmdbuf_t _Nullable gdAcquireCommandBuffer(gd_cmdpool_t _Nonnull pool, int flags)
{
    struct gd_cmdpool* pp = pool;
    gd_cmdbuf_desc_t desc;

    if (fd_cntl(pp->dev_d, GDC_ACQUIRE_CMDBUF, pp->pool_d, flags, &desc) < 0) {
        return NULL;
    }


    struct gd_cmdbuf* cbp = &pp->cmdbuf[desc.index];

    cbp->size = desc.size;
    cbp->base_addr = desc.addr;
    cbp->end_addr = cbp->base_addr + cbp->size;
    cbp->next_addr = cbp->base_addr;
    cbp->overflowed = false;

    return cbp;
}

// Makes sure that an application that continues to use the command buffer by mistake
// doesn't write to it: there is no space for commands anymore. Has to be done before
// the command buffer is given back because another vcpu may acquire it right away.
static void _gdInvalidateCommandBuffer(struct gd_cmdbuf* _Nonnull cbp)
{
    cbp->base_addr = NULL;
    cbp->end_addr = NULL;
    cbp->next_addr = NULL;
}

void gdReleaseCommandBuffer(gd_cmdbuf_t _Nullable cmdbuf)
{
    struct gd_cmdbuf* cbp = cmdbuf;

    if (cbp && cbp->base_addr) {
        _gdInvalidateCommandBuffer(cbp);
        fd_cntl(cbp->pool->dev_d, GDC_RELEASE_CMDBUF, cbp->pool->pool_d, cbp->index);
    }
}

int gdSubmitCommandBuffer(gd_cmdbuf_t _Nonnull cmdbuf, int queue_id)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    const struct gd_cmdbuf saved = *cbp;

    // Not acquired
    if (cbp->base_addr == NULL) {
        errno = EINVAL;
        return -1;
    }

    // Never submit an incomplete command stream
    if (cbp->overflowed) {
        errno = ENOSPC;
        return -1;
    }

    _gdInvalidateCommandBuffer(cbp);
    if (fd_cntl(saved.pool->dev_d, GDC_SUBMIT_CMDBUF, queue_id, saved.pool->pool_d, saved.index) < 0) {
        // It still belongs to us
        *cbp = saved;
        return -1;
    }

    return 0;
}


int gdWaitQueue(gd_device_t _Nonnull device, int queue_id)
{
    struct gd_device* dp = device;

    return fd_cntl(dp->fd, GDC_WAIT_QUEUE, queue_id);
}

int gdDrainQueue(gd_device_t _Nonnull device, int queue_id)
{
    struct gd_device* dp = device;

    return fd_cntl(dp->fd, GDC_DRAIN_QUEUE, queue_id);
}
