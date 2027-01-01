// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/cmds.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>


//XXX
// Should add something similar to Vulkan command validation where we check
// whether arguments are valid, etc.
//XXX


// Reserves 'size' bytes for a command in the command buffer, writes the command
// header and returns a pointer to the command. 'size' must be a multiple of 4.
// Space for the end command is always kept free. Returns NULL, marks the buffer as
// overflowed and sets errno to ENOSPC if the command does not fit.
static void* _Nullable _gdAllocCmd(struct gd_cmdbuf* _Nonnull cbp, int opcode, size_t size)
{
    const size_t avail = cbp->end_addr - cbp->next_addr;

    if (cbp->overflowed || avail < sizeof(gd_op_t) || size > avail - sizeof(gd_op_t)) {
        cbp->overflowed = true;
        errno = ENOSPC;
        return NULL;
    }

    gd_op_t* p = (gd_op_t*)cbp->next_addr;
    p->opcode = opcode;
    p->size = size;
    cbp->next_addr += size;
    return p;
}


//
// Universal Commands
//

void gdCmdBegin(gd_cmdbuf_t _Nonnull cmdbuf)
{
    struct gd_cmdbuf* cbp = cmdbuf;

    cbp->next_addr = cbp->base_addr;
    cbp->overflowed = false;
}

void gdCmdEnd(gd_cmdbuf_t _Nonnull cmdbuf)
{
    struct gd_cmdbuf* cbp = cmdbuf;

    // _gdAllocCmd() always leaves room for the end command. This can only
    // fail if gdCmdEnd() is called more than once.
    if ((size_t)(cbp->end_addr - cbp->next_addr) < sizeof(gd_op_t)) {
        cbp->overflowed = true;
        errno = ENOSPC;
        return;
    }

    gd_op_t* p = (gd_op_t*)cbp->next_addr;

    p->opcode = GD_OP_END;
    p->size = sizeof(gd_op_t);
    cbp->next_addr += sizeof(gd_op_t);
}


//
// VBL Queue Commands
//

void gdCmdBindSpriteImage(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, gd_image_t _Nullable img)
{
    struct gd_image* ip = img;
    struct gd_sprite* sp = spr;
    gd_op_sprite_image_t* p = _gdAllocCmd(cmdbuf, GD_OP_SPRITE_IMAGE, sizeof(gd_op_sprite_image_t));

    if (p) {
        p->spriteId = sp->sprite_d;
        p->imageId = (ip) ? ip->img_d : 0;
    }
}

void gdCmdMoveSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, int16_t x, int16_t y)
{
    struct gd_sprite* sp = spr;
    gd_op_sprite_move_t* p = _gdAllocCmd(cmdbuf, GD_OP_SPRITE_MOVE, sizeof(gd_op_sprite_move_t));

    if (p) {
        p->spriteId = sp->sprite_d;
        p->x = x;
        p->y = y;
    }
}

void gdCmdShowSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, bool isVisible)
{
    struct gd_sprite* sp = spr;
    gd_op_sprite_show_t* p = _gdAllocCmd(cmdbuf, GD_OP_SPRITE_SHOW, sizeof(gd_op_sprite_show_t));

    if (p) {
        p->spriteId = sp->sprite_d;
        p->visible = isVisible;
    }
}

void gdCmdClut(gd_cmdbuf_t _Nonnull cmdbuf, size_t idx, size_t count, const gd_rgb32_t* _Nonnull entries)
{
    // Amiga: 4 bits per color component. The size of a command is a multiple of 4
    const size_t size = (offsetof(gd_op_clut_rgb4_t, color) + count * sizeof(uint16_t) + 3) & ~3;
    gd_op_clut_rgb4_t* p = _gdAllocCmd(cmdbuf, GD_OP_CLUT_RGB4, size);

    if (p) {
        p->index = idx;
        p->count = count;

        for (size_t i = 0; i < count; i++) {
            const gd_rgb32_t color = entries[i];

            p->color[i] = (GD_RGB32_RED(color) >> 4) << 8 | (GD_RGB32_GREEN(color) >> 4) << 4 | (GD_RGB32_BLUE(color) >> 4);
        }
    }
}
