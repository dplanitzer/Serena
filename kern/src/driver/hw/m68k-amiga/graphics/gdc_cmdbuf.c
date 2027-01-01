// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include "video_conf.h"
#include <ext/math.h>
#include <ext/queue.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>

typedef struct cmdbuf {
    deque_node_t            chain;
    int                     id;
    pid_t                   ownerPid;
    size_t                  byteSize;
    const char* _Nonnull    op;
    const char* _Nonnull    opEnd;
} cmdbuf_t;


static int      g_next_cmdimg_id = 1;
static deque_t  g_cmdbuf_list;



static cmdbuf_t* _Nullable _cmdbuf_for_id(pid_t pid, int id)
{
    deque_for_each(&g_cmdbuf_list, struct cmdbuf, it,
        if ((it->id == id) && (it->ownerPid == pid)) {
            return it;
        }
    )
    return NULL;
}



errno_t gdcCreateCommandBuffer(pid_t pid, size_t reqSize, gd_cmdbuf_desc_t* _Nonnull desc)
{
    decl_try_err();
    cmdbuf_t* cmdbuf;
    void* opbuf;

    if (reqSize < sizeof(gd_op_t) || reqSize > SIZE_KB(8)) {
        return EINVAL;
    }

    // The size of a command is always a multiple of 4
    reqSize = __Ceil_PowerOf2(reqSize, 4);

    err = kalloc_cleared(sizeof(struct cmdbuf), (void**)&cmdbuf);
    if (err != EOK) {
        return err;
    }

    err = kalloc_cleared(reqSize, &opbuf);
    if (err != EOK) {
        kfree(cmdbuf);
        return err;
    }


    cmdbuf->id = g_next_cmdimg_id++;
    cmdbuf->ownerPid = pid;
    cmdbuf->byteSize = reqSize;
    cmdbuf->op = opbuf;
    cmdbuf->opEnd =  cmdbuf->op + cmdbuf->byteSize;

    desc->addr = (void*)cmdbuf->op;
    desc->size = cmdbuf->byteSize;
    desc->id = cmdbuf->id;

    deque_add_first(&g_cmdbuf_list, &cmdbuf->chain);

    return EOK;
}

static void _gdcDestroyCommandBuffer(cmdbuf_t* _Nonnull cmdbuf)
{
    deque_remove(&g_cmdbuf_list, &cmdbuf->chain);
    kfree(cmdbuf->op);
    kfree(cmdbuf);
}

errno_t gdcDestroyCommandBuffer(pid_t pid, int id)
{
    if (id == 0) {
        return EOK;
    }

    cmdbuf_t* cmdbuf = _cmdbuf_for_id(pid, id);
    if (cmdbuf == NULL) {
        return EINVAL;
    }

    _gdcDestroyCommandBuffer(cmdbuf);

    return EOK;
}

void gdcDestroyCommandBuffersOwnedBy(pid_t pid)
{
    deque_for_each(&g_cmdbuf_list, struct cmdbuf, it,
        if (it->ownerPid == pid) {
            _gdcDestroyCommandBuffer(it);
        }
    )
}


// Executes a single VBL queue command. 'op->size' is valid. A command that refers
// to a sprite or an image that doesn't exist has no effect.
static errno_t _exec_vbl_cmd(pid_t pid, const gd_op_t* _Nonnull op, size_t size)
{
    switch (op->opcode) {
        case GD_OP_SPRITE_IMAGE: {
            const gd_op_sprite_image_t* ip = (const gd_op_sprite_image_t*)op;

            if (size < sizeof(gd_op_sprite_image_t)) {
                return EINVAL;
            }
            (void)gdcBindSpriteImage(pid, ip->spriteId, ip->imageId);
            break;
        }

        case GD_OP_SPRITE_MOVE: {
            const gd_op_sprite_move_t* ip = (const gd_op_sprite_move_t*)op;

            if (size < sizeof(gd_op_sprite_move_t)) {
                return EINVAL;
            }
            (void)gdcMoveSprite(pid, ip->spriteId, ip->x, ip->y);
            break;
        }

        case GD_OP_SPRITE_SHOW: {
            const gd_op_sprite_show_t* ip = (const gd_op_sprite_show_t*)op;

            if (size < sizeof(gd_op_sprite_show_t)) {
                return EINVAL;
            }
            (void)gdcShowSprite(pid, ip->spriteId, ip->visible != 0);
            break;
        }

        default:
            // Not for this queue
            break;
    }

    return EOK;
}

// Executes the commands in the command buffer. Skips the commands that the queue
// does not support. Stops with EINVAL at a command that has an invalid size. A
// command buffer that ends without a GD_OP_END command is treated as if it would
// end with one.
static errno_t _exec_cmds(const cmdbuf_t* _Nonnull cmdbuf, int queue_id)
{
    decl_try_err();
    const char* ip = cmdbuf->op;

    while (err == EOK && ip < cmdbuf->opEnd) {
        // There is always room for a header because the size of the buffer and the
        // sizes of all commands are multiples of the header size
        const gd_op_t* op = (const gd_op_t*)ip;
        const size_t size = op->size;

        if (size < sizeof(gd_op_t) || (size & 3) != 0 || size > (size_t)(cmdbuf->opEnd - ip)) {
            return EINVAL;
        }
        if (op->opcode == GD_OP_END) {
            break;
        }

        if (queue_id == GD_VBL_QUEUE) {
            err = _exec_vbl_cmd(cmdbuf->ownerPid, op, size);
        }

        ip += size;
    }

    return err;
}

errno_t gdcSubmitCommandBuffer(pid_t pid, int queue_id, int cmds_id)
{
    const cmdbuf_t* cmdbuf = _cmdbuf_for_id(pid, cmds_id);

    if (cmdbuf == NULL) {
        return EINVAL;
    }

    switch (queue_id) {
        case GD_GRAPHICS_QUEUE:
        case GD_VBL_QUEUE:
            return _exec_cmds(cmdbuf, queue_id);

        default:
            return EINVAL;
    }
}
