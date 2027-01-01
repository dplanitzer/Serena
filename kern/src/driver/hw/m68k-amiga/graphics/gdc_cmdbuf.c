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


// Command buffer state
#define CMDBUF_STATE_FREE       0   // in the free list of its pool
#define CMDBUF_STATE_ACQUIRED   1   // owned by the application
#define CMDBUF_STATE_SUBMITTED  2   // owned by the driver

typedef struct cmdbuf {
    struct cmdbuf* _Nullable    next;
    struct cmdpool* _Nonnull    pool;
    int                         index;      // index in the pool
    int8_t                      state;
    int8_t                      imageCount; // number of images in 'images'
    char* _Nonnull              op;
    char* _Nonnull              opEnd;

    // The images that the commands refer to. They are retained from the time the
    // command buffer is submitted until it is retired. An image is stored at the index
    // of its image table slot. So an image id in a command leads directly to the image.
    // This is not stored in the command itself because the application is able to write
    // to the commands at any time.
    image_t* _Nullable          images[IMAGE_TABLE_SIZE];
} cmdbuf_t;


typedef struct cmdpool {
    deque_node_t            chain;
    int                     id;
    pid_t                   ownerPid;
    size_t                  byteSize;   // size of a command buffer
    size_t                  capacity;   // maximum number of command buffers
    size_t                  count;      // number of allocated command buffers
    cmdbuf_t* _Nullable     free;
    cmdbuf_t* _Nullable     cmdbuf[1];  // 'capacity' entries
} cmdpool_t;


static int      g_next_cmdpool_id = 1;
static deque_t  g_cmdpool_list;

// Shared by all pools. So a pool can be destroyed while someone is waiting for one of
// its command buffers. 'g_cmdbuf_change' changes its value every time a command buffer
// becomes available or a pool is destroyed.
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

static void _wakeup_acquirers(void)
{
    atomic_int_fetch_add(&g_cmdbuf_change, 1);
    wq_wakeup(&g_cmdbuf_wq, WAKEUP_ALL | WAKEUP_NO_IMMED_CSW, 0);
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

static void _destroy_cmdpool(cmdpool_t* _Nonnull pool)
{
    deque_remove(&g_cmdpool_list, &pool->chain);
    _free_cmdpool(pool);
    _wakeup_acquirers();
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
    deque_for_each(&g_cmdpool_list, struct cmdpool, it,
        if (it->ownerPid == pid) {
            _destroy_cmdpool(it);
        }
    )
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


        // A change that happens after we have dropped the lock makes the wait return
        // right away
        const int change = atomic_int_load(&g_cmdbuf_change);

        gdcUnlock();
        err = wq_wait_addr(&g_cmdbuf_wq, &g_cmdbuf_change, change, 0, TICKS_MAX);
        gdcLock();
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
    _wakeup_acquirers();
    return EOK;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Command Execution
////////////////////////////////////////////////////////////////////////////////

// Returns the size of the command at 'ip' or 0 if it is not valid. Note that there is
// always room for a command header at 'ip' as long as 'ip' < 'opEnd' because the size
// of the buffer and the sizes of all commands are multiples of the header size.
static size_t _get_cmd_size(const cmdbuf_t* _Nonnull cmdbuf, const char* _Nonnull ip)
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

// Ensures that the image 'id' stays alive until the command buffer is retired. An image
// is only retained once, no matter how many commands refer to it. Returns false if the
// image does not exist.
static bool _retain_image(cmdbuf_t* _Nonnull cmdbuf, int id)
{
    image_t* img = _gdcGetImageById(cmdbuf->pool->ownerPid, id);

    if (img == NULL) {
        return false;
    }

    image_t** p = &cmdbuf->images[_gdcGetImageSlot(id)];
    if (*p == NULL) {
        _gdcRetainImage(img);
        *p = img;
        cmdbuf->imageCount++;
    }
    return true;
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
            if (imageId != 0 && !_retain_image(cmdbuf, imageId)) {
                op->opcode = GD_OP_NOP;
            }
            return EOK;
        }

        case GD_OP_SPRITE_MOVE:
            return (size >= sizeof(gd_op_sprite_move_t)) ? EOK : EINVAL;

        case GD_OP_SPRITE_SHOW:
            return (size >= sizeof(gd_op_sprite_show_t)) ? EOK : EINVAL;

        default:
            // Not for this queue
            return EOK;
    }
}

// Checks all commands before any of them is executed, and retains the images that they
// refer to. A command that refers to an image that doesn't exist is turned into a NOP.
// Fails with EINVAL if a command has an invalid size. No image is retained in this case.
// Commands that the queue does not support are skipped.
static errno_t _preflight(cmdbuf_t* _Nonnull cmdbuf, int queue_id)
{
    decl_try_err();
    char* ip = cmdbuf->op;

    while (ip < cmdbuf->opEnd) {
        gd_op_t* op = (gd_op_t*)ip;
        const size_t size = _get_cmd_size(cmdbuf, ip);

        if (size == 0) {
            err = EINVAL;
            break;
        }
        if (op->opcode == GD_OP_END) {
            break;
        }

        if (queue_id == GD_VBL_QUEUE) {
            err = _preflight_vbl_cmd(cmdbuf, op, size);
            if (err != EOK) {
                break;
            }
        }

        ip += size;
    }

    if (err != EOK) {
        _release_images(cmdbuf);
    }
    return err;
}

// Executes a single VBL queue command. A command that refers to a sprite that doesn't
// exist has no effect.
static void _exec_vbl_cmd(const cmdbuf_t* _Nonnull cmdbuf, const gd_op_t* _Nonnull op)
{
    const pid_t pid = cmdbuf->pool->ownerPid;

    switch (op->opcode) {
        case GD_OP_SPRITE_IMAGE: {
            const gd_op_sprite_image_t* ip = (const gd_op_sprite_image_t*)op;

            (void)gdcBindSpriteImage(pid, ip->spriteId, cmdbuf->images[_gdcGetImageSlot(ip->imageId)]);
            break;
        }

        case GD_OP_SPRITE_MOVE: {
            const gd_op_sprite_move_t* ip = (const gd_op_sprite_move_t*)op;

            (void)gdcMoveSprite(pid, ip->spriteId, ip->x, ip->y);
            break;
        }

        case GD_OP_SPRITE_SHOW: {
            const gd_op_sprite_show_t* ip = (const gd_op_sprite_show_t*)op;

            (void)gdcShowSprite(pid, ip->spriteId, ip->visible != 0);
            break;
        }

        default:
            // Not for this queue
            break;
    }
}

// Executes the commands of a command buffer that has passed the preflight. A command
// buffer that ends without a GD_OP_END command is treated as if it would end with one.
static void _execute(const cmdbuf_t* _Nonnull cmdbuf, int queue_id)
{
    const char* ip = cmdbuf->op;

    while (ip < cmdbuf->opEnd) {
        const gd_op_t* op = (const gd_op_t*)ip;
        const size_t size = _get_cmd_size(cmdbuf, ip);

        // The application may have changed the size after the preflight
        if (size == 0 || op->opcode == GD_OP_END) {
            break;
        }

        if (queue_id == GD_VBL_QUEUE) {
            _exec_vbl_cmd(cmdbuf, op);
        }

        ip += size;
    }
}

// Returns an executed command buffer to its pool
static void _retire(cmdbuf_t* _Nonnull cmdbuf)
{
    _release_images(cmdbuf);
    _put_cmdbuf(cmdbuf);
    _wakeup_acquirers();
}

errno_t gdcSubmitCommandBuffer(pid_t pid, int queue_id, int poolId, int index)
{
    cmdbuf_t* cmdbuf = _acquired_cmdbuf(pid, poolId, index);

    if (cmdbuf == NULL) {
        return EINVAL;
    }
    if (queue_id != GD_GRAPHICS_QUEUE && queue_id != GD_VBL_QUEUE) {
        return EINVAL;
    }

    const errno_t err = _preflight(cmdbuf, queue_id);
    if (err != EOK) {
        return err;
    }

    cmdbuf->state = CMDBUF_STATE_SUBMITTED;
    _execute(cmdbuf, queue_id);
    _retire(cmdbuf);

    return EOK;
}
