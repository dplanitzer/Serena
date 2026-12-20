//
//  gdc_cmdbuf.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/9/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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
        //XXX can not currently do the check for 'ownerPid == pid' because the
        // console is still inside the kernel and it is initialized through a
        // user space system call. So what happens is that the first user space
        // process kicks off the initialization of the console which then
        // allocates a command buffer. That buffer is tagged with the pid of the
        // user space process which then breaks cursor management because the
        // cursor management is done from a kernel vcpu. Thus the pid doesn't
        // match...
        // However we want to move the console out into user space anyway. Bring
        // back the strict check once the console is in user space
        //if ((it->id == id) && (it->ownerPid == pid)) {
        if (it->id == id) {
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

    if (reqSize < sizeof(gd_opcode_t) || reqSize > SIZE_KB(8)) {
        return EINVAL;
    }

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

// Returns true if a command of size '__ilen' bytes that starts at '__ip' fits
// completely inside the command buffer '__cmdbuf'. Expects that '__ip' lies
// inside the command buffer.
#define _cmd_fits(__cmdbuf, __ip, __ilen) \
((size_t)((__cmdbuf)->opEnd - (const char*)(__ip)) >= (size_t)(__ilen))


// Note that the executors below validate that a command fits completely inside
// the command buffer before they look at anything but the opcode. A command
// buffer that ends without a GD_OPCODE_END command is treated as if it would
// end with one.
static errno_t _exec_sprite_cmds(cmdbuf_t* cmdbuf)
{
    decl_try_err();
    const union vio_op* ip = (const union vio_op*)cmdbuf->op;
    size_t ilen;

    while ((const char*)ip < cmdbuf->opEnd) {
        if (!_cmd_fits(cmdbuf, ip, sizeof(gd_opcode_t))) {
            return EINVAL;
        }

        switch (ip->opcode) {
            case GD_OPCODE_END:                // gd_opcode_t
                return EOK;

            case GD_OPCODE_SPRITE_IMAGE:       // gd_op_sprite_image   //XXX will turn into gdCmdSpriteBufferLevel
                ilen = sizeof(struct gd_op_sprite_image);
                if (!_cmd_fits(cmdbuf, ip, ilen)) {
                    return EINVAL;
                }
                try(gdcBindSpriteImage(cmdbuf->ownerPid, ip->sprite_image.spriteId, ip->sprite_image.imageId));
                break;

            case GD_OPCODE_SPRITE_MOVE:        // struct gd_op_sprite_move
                ilen = sizeof(struct gd_op_sprite_move);
                if (!_cmd_fits(cmdbuf, ip, ilen)) {
                    return EINVAL;
                }
                try(gdcMoveSprite(cmdbuf->ownerPid, ip->sprite_move.spriteId, ip->sprite_move.x, ip->sprite_move.y));
                break;

            case GD_OPCODE_SPRITE_SHOW:        // struct gd_op_sprite_show
                ilen = sizeof(struct gd_op_sprite_show);
                if (!_cmd_fits(cmdbuf, ip, ilen)) {
                    return EINVAL;
                }
                try(gdcShowSprite(cmdbuf->ownerPid, ip->sprite_show.spriteId, ip->sprite_show.visible != 0));
                break;

            default:
                return EINVAL;
        }

        ip = (const union vio_op*)((const char*)ip + ilen);
    }

catch:
    return err;
}

static errno_t _exec_transfer_cmds(cmdbuf_t* _Nonnull cmdbuf)
{
    decl_try_err();
    const union vio_op* ip = (const union vio_op*)cmdbuf->op;
    size_t ilen;

    while ((const char*)ip < cmdbuf->opEnd) {
        if (!_cmd_fits(cmdbuf, ip, sizeof(gd_opcode_t))) {
            return EINVAL;
        }

        switch (ip->opcode) {
            case GD_OPCODE_END:                // gd_opcode_t
                return EOK;

            case GD_OPCODE_WRITE_PIXELS: {     // struct gd_op_write_pixels
                // The size of the command depends on the number of plane
                // pointers, which depends on the pixel format. Read the format
                // once so that the size check and the command use the same value.
                if (!_cmd_fits(cmdbuf, ip, sizeof(struct gd_op_write_pixels))) {
                    return EINVAL;
                }

                const gd_pixfmt_t format = ip->write_pixels.format;
                ilen = sizeof(struct gd_op_write_pixels) + (_gdGetPlaneCount(format) - 1) * sizeof(void*);
                if (!_cmd_fits(cmdbuf, ip, ilen)) {
                    return EINVAL;
                }
                try(gdcWritePixels(cmdbuf->ownerPid, ip->write_pixels.dstImageId, &ip->write_pixels.plane[0], ip->write_pixels.bytesPerRow, format));
                break;
            }

            default:
                return EINVAL;
        }

        ip = (const union vio_op*)((const char*)ip + ilen);
    }

catch:
    return err;
}

static errno_t _exec_blit_cmds(cmdbuf_t* _Nonnull cmdbuf)
{
    decl_try_err();
    const union vio_op* ip = (const union vio_op*)cmdbuf->op;
    size_t ilen;

    while ((const char*)ip < cmdbuf->opEnd) {
        if (!_cmd_fits(cmdbuf, ip, sizeof(gd_opcode_t))) {
            return EINVAL;
        }

        switch (ip->opcode) {
            case GD_OPCODE_END:                // gd_opcode_t
                return EOK;

            case GD_OPCODE_CLEAR_PIXELS:       // struct gd_op_clear_pixels
                ilen = sizeof(struct gd_op_clear_pixels);
                if (!_cmd_fits(cmdbuf, ip, ilen)) {
                    return EINVAL;
                }
                try(gdcClearPixels(cmdbuf->ownerPid, ip->clear_pixels.dstImageId));
                break;

            default:
                return EINVAL;
        }

        ip = (const union vio_op*)((const char*)ip + ilen);
    }

catch:
    return err;
}

errno_t gdcSubmitCommandBuffer(pid_t pid, int queue_id, int cmds_id)
{
    decl_try_err();
    cmdbuf_t* cmdbuf = _cmdbuf_for_id(pid, cmds_id);

    if (cmdbuf == NULL) {
        return EINVAL;
    }

    switch (queue_id) {
        case GD_BLIT_QUEUE:
            return _exec_blit_cmds(cmdbuf);

        case GD_TRANSFER_QUEUE:
            return _exec_transfer_cmds(cmdbuf);

        case GD_SPRITE_QUEUE:
            return _exec_sprite_cmds(cmdbuf);

        default:
            return EINVAL;
    }
}
