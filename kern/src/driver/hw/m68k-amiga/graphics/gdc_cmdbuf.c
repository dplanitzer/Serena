// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <ext/atomic.h>
#include <ext/math.h>
#include <ext/queue.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>

#define MAX_CMDPOOL_CAPACITY    64
#define MAX_CMDBUF_SIZE         SIZE_KB(8)


static int      g_next_cmdpool_id = 1;
static deque_t  g_cmdpool_list;

// Sequence number of the last submitted command buffer
static unsigned int     g_submit_seq_no;

// Shared by all pools. So a pool can be destroyed while someone is waiting for one of
// its command buffers. 'g_cmdbuf_change' changes its value every time a command buffer
// becomes available, a pool is destroyed or _gdcRetire() has done its work.
static struct waitqueue     g_cmdbuf_wq;
static volatile atomic_int  g_cmdbuf_change;


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Command Buffer Pools
////////////////////////////////////////////////////////////////////////////////

static cmdpool_t* _Nullable _cmdpool_for_id(pid_t pid, int id)
{
    deque_for_each(&g_cmdpool_list, struct cmdpool, it,
        if ((it->id == id) && (it->ownerPid == pid)) {
            return it;
        }
    )
    return NULL;
}

static cmdpool_t* _Nullable _cmdpool_for_pid(pid_t pid)
{
    deque_for_each(&g_cmdpool_list, struct cmdpool, it,
        if (it->ownerPid == pid) {
            return it;
        }
    )
    return NULL;
}

// Returns the command buffer if it is currently owned by the application
static cmdbuf_t* _Nullable _acquired_cmdbuf(pid_t pid, int poolId, int index)
{
    cmdpool_t* pool = _cmdpool_for_id(pid, poolId);

    if (pool && index >= 0 && (size_t)index < pool->count && pool->cmdbuf[index]->state == CMDBUF_STATE_ACQUIRED) {
        return pool->cmdbuf[index];
    }
    else {
        return NULL;
    }
}

static void _signal_change(void)
{
    atomic_int_fetch_add(&g_cmdbuf_change, 1);
    wq_wakeup(&g_cmdbuf_wq, WAKEUP_ALL | WAKEUP_NO_IMMED_CSW, 0);
}

// Waits for the next call of _signal_change(). Drops the gdc lock while it is waiting.
// Returns EABORTED if the wait was interrupted. This doesn't happen if 'flags' contains
// SIGWAIT_NOABORT.
static errno_t _wait_for_change(int flags)
{
    // A change that happens after we have dropped the lock makes the wait return
    // right away
    const int change = atomic_int_load(&g_cmdbuf_change);

    gdcUnlock();
    const errno_t err = wq_wait_addr(&g_cmdbuf_wq, &g_cmdbuf_change, change, flags, TICKS_MAX);
    gdcLock();

    return err;
}

static bool _is_valid_queue(int queue_id)
{
    return queue_id == GD_GRAPHICS_QUEUE || queue_id == GD_VBL_QUEUE;
}

static void _put_cmdbuf(cmdbuf_t* _Nonnull cmdbuf)
{
    cmdpool_t* pool = cmdbuf->pool;

    cmdbuf->state = CMDBUF_STATE_FREE;
    cmdbuf->next = pool->free;
    pool->free = cmdbuf;
}

// Allocates one more command buffer and adds it to the free list
static errno_t _grow_cmdpool(cmdpool_t* _Nonnull pool)
{
    decl_try_err();
    cmdbuf_t* cmdbuf;

    err = kalloc_cleared(sizeof(struct cmdbuf), (void**)&cmdbuf);
    if (err != EOK) {
        return err;
    }

    err = kalloc_cleared(pool->byteSize, (void**)&cmdbuf->op);
    if (err != EOK) {
        kfree(cmdbuf);
        return err;
    }

    cmdbuf->opEnd = cmdbuf->op + pool->byteSize;
    cmdbuf->pool = pool;
    cmdbuf->index = pool->count;
    pool->cmdbuf[pool->count++] = cmdbuf;
    _put_cmdbuf(cmdbuf);

    return EOK;
}

static void _free_cmdpool(cmdpool_t* _Nonnull pool)
{
    for (size_t i = 0; i < pool->count; i++) {
        kfree(pool->cmdbuf[i]->op);
        kfree(pool->cmdbuf[i]);
    }
    kfree(pool);
}

static bool _has_submitted_cmdbufs(const cmdpool_t* _Nonnull pool)
{
    for (size_t i = 0; i < pool->count; i++) {
        if (pool->cmdbuf[i]->state == CMDBUF_STATE_SUBMITTED) {
            return true;
        }
    }
    return false;
}

// Drops the gdc lock if it has to wait for a running blit
static void _destroy_cmdpool(cmdpool_t* _Nonnull pool)
{
    // No one else is able to find and use the pool from now on
    deque_remove(&g_cmdpool_list, &pool->chain);


    // Take all its command buffers away from the interrupt handlers. Aborts are ignored
    // because the process may be terminating, and it is a short wait
    _gdcDrainVblQueue(pool->ownerPid, pool);
    _gdcDrainGfxQueue(pool->ownerPid, pool);
    _gdcRetire();

    while (_has_submitted_cmdbufs(pool)) {
        (void)_wait_for_change(SIGWAIT_NOABORT);
    }


    _free_cmdpool(pool);
    _signal_change();
}


errno_t gdcCreateCommandBufferPool(pid_t pid, size_t capacity, size_t byteSize, int flags, int* _Nonnull pOutId)
{
    decl_try_err();
    cmdpool_t* pool;

    if (capacity < 1 || capacity > MAX_CMDPOOL_CAPACITY) {
        return EINVAL;
    }
    if (byteSize < sizeof(gd_op_t) || byteSize > MAX_CMDBUF_SIZE) {
        return EINVAL;
    }
    if ((flags & ~GD_POOL_PREALLOCATE) != 0) {
        return EINVAL;
    }


    err = kalloc_cleared(sizeof(struct cmdpool) + (capacity - 1) * sizeof(cmdbuf_t*), (void**)&pool);
    if (err != EOK) {
        return err;
    }

    pool->id = g_next_cmdpool_id++;
    pool->ownerPid = pid;
    pool->byteSize = __Ceil_PowerOf2(byteSize, 4);  // The size of a command is always a multiple of 4
    pool->capacity = capacity;

    if ((flags & GD_POOL_PREALLOCATE) != 0) {
        while (pool->count < capacity) {
            err = _grow_cmdpool(pool);
            if (err != EOK) {
                _free_cmdpool(pool);
                return err;
            }
        }
    }

    deque_add_first(&g_cmdpool_list, &pool->chain);
    *pOutId = pool->id;

    return EOK;
}

errno_t gdcDestroyCommandBufferPool(pid_t pid, int id)
{
    cmdpool_t* pool = _cmdpool_for_id(pid, id);

    if (pool == NULL) {
        return EINVAL;
    }

    _destroy_cmdpool(pool);
    return EOK;
}

void gdcDestroyCommandBufferPoolsOwnedBy(pid_t pid)
{
    // The list may change while a pool is destroyed
    cmdpool_t* pool;

    while ((pool = _cmdpool_for_pid(pid)) != NULL) {
        _destroy_cmdpool(pool);
    }
}

errno_t gdcAcquireCommandBuffer(pid_t pid, int poolId, int flags, gd_cmdbuf_desc_t* _Nonnull pOutDesc)
{
    decl_try_err();
    cmdpool_t* pool;

    if ((flags & ~GD_NONBLOCK) != 0) {
        return EINVAL;
    }


    for (;;) {
        // The pool may have been destroyed while we were waiting
        pool = _cmdpool_for_id(pid, poolId);
        if (pool == NULL) {
            return EINVAL;
        }

        if (pool->free == NULL && pool->count < pool->capacity) {
            err = _grow_cmdpool(pool);
            if (err != EOK) {
                return err;
            }
        }
        if (pool->free) {
            break;
        }

        if ((flags & GD_NONBLOCK) != 0) {
            return EAGAIN;
        }

        err = _wait_for_change(0);
        if (err != EOK) {
            return err;
        }
    }


    cmdbuf_t* cmdbuf = pool->free;

    pool->free = cmdbuf->next;
    cmdbuf->next = NULL;
    cmdbuf->state = CMDBUF_STATE_ACQUIRED;

    pOutDesc->addr = cmdbuf->op;
    pOutDesc->size = pool->byteSize;
    pOutDesc->index = cmdbuf->index;

    return EOK;
}

errno_t gdcReleaseCommandBuffer(pid_t pid, int poolId, int index)
{
    cmdbuf_t* cmdbuf = _acquired_cmdbuf(pid, poolId, index);

    if (cmdbuf == NULL) {
        return EINVAL;
    }

    _put_cmdbuf(cmdbuf);
    _signal_change();
    return EOK;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Preflight
////////////////////////////////////////////////////////////////////////////////

size_t _gdcGetCmdSize(const cmdbuf_t* _Nonnull cmdbuf, const char* _Nonnull ip)
{
    const size_t size = ((const gd_op_t*)ip)->size;

    if (size >= sizeof(gd_op_t) && (size & 3) == 0 && size <= (size_t)(cmdbuf->opEnd - ip)) {
        return size;
    }
    else {
        return 0;
    }
}

static void _release_images(cmdbuf_t* _Nonnull cmdbuf)
{
    for (int i = 0; cmdbuf->imageCount > 0; i++) {
        if (cmdbuf->images[i]) {
            _gdcReleaseImage(cmdbuf->images[i]);
            cmdbuf->images[i] = NULL;
            cmdbuf->imageCount--;
        }
    }
}

// Ensures that the image stays alive until the command buffer is retired. An image is
// only retained once, no matter how many commands refer to it.
static void _retain_image(cmdbuf_t* _Nonnull cmdbuf, image_t* _Nonnull img)
{
    image_t** p = &cmdbuf->images[_gdcGetImageSlot(_gdcGetImageId(img))];

    if (*p == NULL) {
        _gdcRetainImage(img);
        *p = img;
        cmdbuf->imageCount++;
    }
}

static bool _is_sprite_image(const image_t* _Nonnull img)
{
    // The width was checked when the image was created
    return _gdcGetImagePixelFormat(img) == GD_RGB_SPRITE_2
        && _gdcGetImageHeight(img) <= MAX_SPRITE_HEIGHT;
}

static errno_t _preflight_vbl_cmd(cmdbuf_t* _Nonnull cmdbuf, gd_op_t* _Nonnull op, size_t size)
{
    switch (op->opcode) {
        case GD_OP_SPRITE_IMAGE: {
            const gd_op_sprite_image_t* ip = (const gd_op_sprite_image_t*)op;

            if (size < sizeof(gd_op_sprite_image_t)) {
                return EINVAL;
            }

            // 0 means that the current image should be unbound
            const int imageId = ip->imageId;
            if (imageId != 0) {
                image_t* img = _gdcGetImageById(cmdbuf->pool->ownerPid, imageId);

                if (img && _is_sprite_image(img)) {
                    _retain_image(cmdbuf, img);
                }
                else {
                    op->opcode = GD_OP_NOP;
                }
            }
            return EOK;
        }

        case GD_OP_SPRITE_MOVE:
            return (size >= sizeof(gd_op_sprite_move_t)) ? EOK : EINVAL;

        case GD_OP_SPRITE_SHOW:
            return (size >= sizeof(gd_op_sprite_show_t)) ? EOK : EINVAL;

        case GD_OP_COLLISION:
            return (size >= sizeof(gd_op_collision_t)) ? EOK : EINVAL;

        case GD_OP_SWAP_BUFFERS:
            cmdbuf->hasSwap = true;
            return EOK;

        case GD_OP_CLUT_RGB8: {
            const gd_op_clut_rgb8_t* ip = (const gd_op_clut_rgb8_t*)op;

            return (size >= _gdcGetClutCmdSize(0) && size >= _gdcGetClutCmdSize((size_t)ip->count)) ? EOK : EINVAL;
        }

        default:
            // Not for this queue
            return EOK;
    }
}

// An image that a blit refers to
typedef struct blit_image {
    int     id;
    int32_t planeSize;  // NO_PLANES if the image doesn't exist or can't be used
    int32_t bytesPerRow;
} blit_image_t;

// No blit is valid with this plane size. See _is_valid_channel()
#define NO_PLANES   (-4)


// Looks the image up and retains it. Commands that follow each other usually refer to the
// same image. So this isn't done for every single command.
static void _get_blit_image(cmdbuf_t* _Nonnull cmdbuf, int id, blit_image_t* _Nonnull pOutImage)
{
    image_t* img = _gdcGetImageById(cmdbuf->pool->ownerPid, id);

    pOutImage->id = id;

    // The planes of a sprite image are not separate
    if (img && _gdcGetImagePixelFormat(img) != GD_RGB_SPRITE_2) {
        pOutImage->bytesPerRow = _gdcGetImageBytesPerRow(img);
        pOutImage->planeSize = pOutImage->bytesPerRow * _gdcGetImageHeight(img);
        _retain_image(cmdbuf, img);
    }
    else {
        pOutImage->planeSize = NO_PLANES;
    }
}

// Returns true if the hardware is able to do a blit of this size
#define _is_valid_size(__ip) \
((__ip)->width > 0 && (__ip)->width <= g_blit_limits.maxWidth \
    && (__ip)->height > 0 && (__ip)->height <= g_blit_limits.maxHeight)

// Returns true if a channel of a blit stays inside of a plane. The size must be valid. One
// more word is allowed at both ends. See IMAGE_GUARD_SIZE.
static bool _is_valid_channel(const gd_op_blit_t* _Nonnull ip, int32_t planeSize, int32_t offset, int16_t modulo)
{
    const int32_t rowSize = (int32_t)ip->width << 1;
    const int32_t lastRow = ((int32_t)ip->height - 1) * (rowSize + modulo);
    int32_t lo, hi;     // first and last word

    if (((offset | modulo) & 1) != 0 || offset < -2 || offset > planeSize) {
        return false;
    }

    if ((ip->bltcon1 & BLTCON1F_DESC) == 0) {
        lo = offset + __min(lastRow, 0);
        hi = offset + __max(lastRow, 0) + rowSize - 2;
    }
    else {
        lo = offset - __max(lastRow, 0) - (rowSize - 2);
        hi = offset - __min(lastRow, 0);
    }

    return lo >= -2 && hi <= planeSize;
}

// Returns true if all pixels of a line are inside of the plane. A line never turns around.
// So it's enough to look at the first and the last pixel.
static bool _is_valid_line(const gd_op_line_t* _Nonnull ip, const blit_image_t* _Nonnull dst)
{
    if (ip->height == 0 || ip->height > g_blit_limits.maxHeight || ip->width != 2
        || ip->dstOffset < 0 || ip->dstOffset >= dst->planeSize     // also if there is no image
        || ip->bltcmod != dst->bytesPerRow || ip->bltdmod != dst->bytesPerRow
        || ((ip->dstOffset | ip->bltaptl | ip->bltamod | ip->bltbmod) & 1) != 0
        || ip->bltamod > 0 || ip->bltbmod < 0
        || ip->bltaptl < ip->bltamod || ip->bltaptl >= ip->bltbmod
        || (ip->bltaptl < 0) != ((ip->bltcon1 & BLTCON1F_SIGN) != 0)) {
        return false;
    }

    // The number of steps along the longer and the shorter axis. The divisor isn't 0 because
    // bltamod <= bltaptl < bltbmod
    const int32_t nmax = (int32_t)ip->height - 1;
    const int32_t nmin = ((int32_t)ip->bltbmod * nmax + ip->bltaptl - ip->bltamod) / ((int32_t)ip->bltbmod - ip->bltamod);
    const bool isMaxNeg = (ip->bltcon1 & BLTCON1F_AUL) != 0;
    const bool isMinNeg = (ip->bltcon1 & BLTCON1F_SUL) != 0;
    const int32_t dmax = (isMaxNeg) ? -nmax : nmax;
    const int32_t dmin = (isMinNeg) ? -nmin : nmin;
    int32_t x = ((ip->dstOffset % dst->bytesPerRow) << 3) + (ip->bltcon0 >> 12);
    int32_t y = ip->dstOffset / dst->bytesPerRow;

    if ((ip->bltcon1 & BLTCON1F_SUD) != 0) {
        x += dmax;
        y += dmin;
    }
    else {
        x += dmin;
        y += dmax;
    }

    return x >= 0 && x < (dst->bytesPerRow << 3) && y >= 0 && y < dst->planeSize / dst->bytesPerRow;
}

// An application may submit many small blits. So this has to be fast
static errno_t _preflight_gfx(cmdbuf_t* _Nonnull cmdbuf)
{
    blit_image_t dst = {0, NO_PLANES, 0};   // 0 is never a valid id
    blit_image_t src = {0, NO_PLANES, 0};
    const char* end = cmdbuf->opEnd;
    char* ip = cmdbuf->op;

    while (ip < end) {
        gd_op_blit_t* op = (gd_op_blit_t*)ip;
        const size_t size = op->op.size;
        const int opcode = op->op.opcode;

        // See _gdcGetCmdSize()
        if (size == 0 || (size & 3) != 0 || size > (size_t)(end - ip)) {
            return EINVAL;
        }
        if (opcode == GD_OP_END) {
            break;
        }

        if (opcode == GD_OP_BLIT) {
            if (size < sizeof(gd_op_blit_t)) {
                return EINVAL;
            }

            if (op->dstImageId != dst.id) {
                _get_blit_image(cmdbuf, op->dstImageId, &dst);
            }
            bool isValid = _is_valid_size(op) && _is_valid_channel(op, dst.planeSize, op->dstOffset, op->dstModulo);

            if (isValid && (op->bltcon0 & (BLTCON0F_USEA | BLTCON0F_USEB)) != 0) {
                if (op->srcImageId != src.id) {
                    _get_blit_image(cmdbuf, op->srcImageId, &src);
                }
                isValid = _is_valid_channel(op, src.planeSize, op->srcOffset, op->srcModulo);
            }

            if (!isValid) {
                op->op.opcode = GD_OP_NOP;
            }
        }
        else if (opcode == GD_OP_LINE) {
            if (size < sizeof(gd_op_line_t)) {
                return EINVAL;
            }

            if (op->dstImageId != dst.id) {
                _get_blit_image(cmdbuf, op->dstImageId, &dst);
            }
            if (!_is_valid_line((const gd_op_line_t*)op, &dst)) {
                op->op.opcode = GD_OP_NOP;
            }
        }

        ip += size;
    }

    return EOK;
}

static errno_t _preflight_vbl(cmdbuf_t* _Nonnull cmdbuf)
{
    char* ip = cmdbuf->op;

    cmdbuf->hasSwap = false;

    while (ip < cmdbuf->opEnd) {
        gd_op_t* op = (gd_op_t*)ip;
        const size_t size = _gdcGetCmdSize(cmdbuf, ip);

        if (size == 0) {
            return EINVAL;
        }
        if (op->opcode == GD_OP_END) {
            break;
        }

        const errno_t err = _preflight_vbl_cmd(cmdbuf, op, size);
        if (err != EOK) {
            return err;
        }

        ip += size;
    }

    return EOK;
}

// Checks all commands before any of them is executed, and retains the images that they
// refer to. A command that refers to an image that doesn't exist or that can't be used for
// the command is turned into a NOP.
// Fails with EINVAL if a command has an invalid size. No image is retained in this case.
// Commands that the queue does not support are skipped.
static errno_t _preflight(cmdbuf_t* _Nonnull cmdbuf, int queue_id)
{
    const errno_t err = (queue_id == GD_VBL_QUEUE) ? _preflight_vbl(cmdbuf) : _preflight_gfx(cmdbuf);

    if (err != EOK) {
        _release_images(cmdbuf);
    }
    return err;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Submit & Retire
////////////////////////////////////////////////////////////////////////////////

errno_t gdcSubmitCommandBuffer(pid_t pid, int queue_id, int poolId, int index)
{
    cmdbuf_t* cmdbuf = _acquired_cmdbuf(pid, poolId, index);

    if (cmdbuf == NULL || !_is_valid_queue(queue_id)) {
        return EINVAL;
    }

    const errno_t err = _preflight(cmdbuf, queue_id);
    if (err != EOK) {
        return err;
    }

    cmdbuf->state = CMDBUF_STATE_SUBMITTED;
    cmdbuf->queueId = queue_id;
    cmdbuf->seqNo = ++g_submit_seq_no;

    if (queue_id == GD_VBL_QUEUE) {
        _gdcEnqueueVblCmds(cmdbuf);
    }
    else {
        _gdcEnqueueGfxCmds(cmdbuf);
    }

    return EOK;
}

// The sprites take over the images that the executed command buffers have bound. A
// sprite may already show an image that was bound by a command buffer that is still
// waiting to be retired. This image is alive too because the command buffer has retained
// it.
static void _sync_sprite_images(void)
{
    for (int i = 0; i < SPRITE_COUNT; i++) {
        sprite_channel_t* scp = &g_sprite[i];
        image_t* img = scp->image;

        if (scp->retainedImage != img) {
            if (img) {
                _gdcRetainImage(img);
            }
            _gdcReleaseImage(scp->retainedImage);
            scp->retainedImage = img;
        }
    }
}

// Releases the images of the executed command buffers and returns them to their pools
static void _retire_cmdbufs(cmdbuf_t* _Nullable cmdbuf)
{
    while (cmdbuf) {
        cmdbuf_t* next = cmdbuf->next;

        _release_images(cmdbuf);
        _put_cmdbuf(cmdbuf);
        cmdbuf = next;
    }
}

void _gdcRetire(void)
{
    _gdcFreeRetiredCopperProgs();

    // The order is important: the images of the command buffers must not be released
    // before the sprites have retained them
    cmdbuf_t* cmdbuf = _gdcTakeExecutedVblCmds();
    _sync_sprite_images();

    // The back buffer must have its new name before the application is told that the swap
    // is done
    _gdcUpdateBufferNames();
    _retire_cmdbufs(cmdbuf);

    _retire_cmdbufs(_gdcTakeExecutedGfxCmds());

    _signal_change();
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Waiting
////////////////////////////////////////////////////////////////////////////////

#define ANY_PID -1

// Returns true if the process has submitted a command buffer to the queue that isn't
// retired yet and isn't newer than 'seqNo'. ANY_PID stands for all processes.
static bool _has_submitted(pid_t pid, int queue_id, unsigned int seqNo)
{
    deque_for_each(&g_cmdpool_list, struct cmdpool, it,
        if (it->ownerPid == pid || pid == ANY_PID) {
            for (size_t i = 0; i < it->count; i++) {
                const cmdbuf_t* cp = it->cmdbuf[i];

                if (cp->state == CMDBUF_STATE_SUBMITTED && cp->queueId == queue_id && (int)(cp->seqNo - seqNo) <= 0) {
                    return true;
                }
            }
        }
    )
    return false;
}

errno_t gdcWaitQueue(pid_t pid, int queue_id)
{
    const unsigned int seqNo = g_submit_seq_no;

    if (!_is_valid_queue(queue_id)) {
        return EINVAL;
    }

    while (_has_submitted(pid, queue_id, seqNo)) {
        const errno_t err = _wait_for_change(0);

        if (err != EOK) {
            return err;
        }
    }
    return EOK;
}

errno_t gdcDrainQueue(pid_t pid, int queue_id)
{
    if (!_is_valid_queue(queue_id)) {
        return EINVAL;
    }

    if (queue_id == GD_VBL_QUEUE) {
        _gdcDrainVblQueue(pid, NULL);
        _gdcRetire();
    }
    else {
        const unsigned int seqNo = g_submit_seq_no;

        _gdcDrainGfxQueue(pid, NULL);
        _gdcRetire();

        // Wait for the blit that is running right now
        while (_has_submitted(pid, queue_id, seqNo)) {
            (void)_wait_for_change(SIGWAIT_NOABORT);
        }
    }
    return EOK;
}

errno_t _gdcWaitForPendingImages(void)
{
    decl_try_err();
    const unsigned int seqNo = g_submit_seq_no;

    _gdcRetire();

    if (_gdcIsVblWorkPending()) {
        err = _wait_for_change(0);
    }
    while (err == EOK && _has_submitted(ANY_PID, GD_GRAPHICS_QUEUE, seqNo)) {
        err = _wait_for_change(0);
    }
    return err;
}
