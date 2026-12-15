//
//  cmds.c
//  libgd
//
//  Created by Dietmar Planitzer on 8/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "gd_priv.h"
#include <gd/cmds.h>
#include <errno.h>
#include <stdlib.h>


//XXX
// Should add something similar to Vulkan command validation where we check
// whether arguments are valid, etc.
//XXX

static int8_t _gdGetPlaneCount(gd_pixfmt_t format)
{
    switch (format) {
        case GD_RGB_SPRITE_2:
        case GD_COLOR_INDEX1:
            return 1;

        case GD_COLOR_INDEX2:
            return 2;

        case GD_COLOR_INDEX3:
            return 3;

        case GD_COLOR_INDEX4:
            return 4;

        case GD_COLOR_INDEX5:
            return 5;

        case GD_RGB_HAM_6:
        case GD_RGB_EHB_6:
        case GD_COLOR_INDEX6:
            return 6;

        case GD_COLOR_INDEX7:
            return 7;

        case GD_COLOR_INDEX8:
            return 8;
            
        default:
            return 1;
    }
}


// Reserves 'size' bytes for a command in the command buffer and returns a
// pointer to the reserved space. Space for the end command is always kept
// free. Returns NULL, marks the buffer as overflowed and sets errno to ENOSPC
// if the command does not fit.
static void* _Nullable _gdAllocCmd(struct gd_cmdbuf* _Nonnull cbp, size_t size)
{
    const size_t avail = cbp->end_addr - cbp->next_addr;

    if (cbp->overflowed || avail < sizeof(gd_opcode_t) || size > avail - sizeof(gd_opcode_t)) {
        cbp->overflowed = true;
        errno = ENOSPC;
        return NULL;
    }

    void* p = cbp->next_addr;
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
    // fail if the whole buffer is smaller than an opcode.
    if ((size_t)(cbp->end_addr - cbp->next_addr) < sizeof(gd_opcode_t)) {
        cbp->overflowed = true;
        errno = ENOSPC;
        return;
    }

    gd_opcode_t* p = (gd_opcode_t*)cbp->next_addr;

    *p = GD_OPCODE_END;
    cbp->next_addr += sizeof(gd_opcode_t);
}


//
// Transfer Queue Commands
//

void gdCmdWritePixels(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull img, const void* _Nonnull planes[], size_t bytesPerRow, gd_pixfmt_t format)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    struct gd_image* ip = img;
    const size_t pcnt = _gdGetPlaneCount(format);
    struct gd_op_write_pixels* p = _gdAllocCmd(cbp, sizeof(struct gd_op_write_pixels) + (pcnt - 1) * sizeof(void*));

    if (p == NULL) {
        return;
    }

    p->opcode = GD_OPCODE_WRITE_PIXELS;
    p->dstImageId = ip->img_d;
    p->bytesPerRow = bytesPerRow;
    p->format = format;
    
    for (size_t i = 0; i < pcnt; i++) {
        p->plane[i] = planes[i];
    }
}

void gdCmdClearPixels(gd_cmdbuf_t _Nonnull cmdbuf, gd_image_t _Nonnull img)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    struct gd_image* ip = img;
    struct gd_op_clear_pixels* p = _gdAllocCmd(cbp, sizeof(struct gd_op_clear_pixels));

    if (p == NULL) {
        return;
    }

    p->opcode = GD_OPCODE_CLEAR_PIXELS;
    p->dstImageId = ip->img_d;
}


//
// Sprite Queue Commands
//

void gdCmdBindSpriteImage(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, gd_image_t _Nonnull img)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    struct gd_image* ip = img;
    struct gd_sprite* sp = spr;
    struct gd_op_sprite_image* p = _gdAllocCmd(cbp, sizeof(struct gd_op_sprite_image));

    if (p == NULL) {
        return;
    }

    p->opcode = GD_OPCODE_SPRITE_IMAGE;
    p->spriteId = sp->sprite_d;
    p->imageId = ip->img_d;
}

void gdCmdMoveSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, int16_t x, int16_t y)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    struct gd_sprite* sp = spr;
    struct gd_op_sprite_move* p = _gdAllocCmd(cbp, sizeof(struct gd_op_sprite_move));

    if (p == NULL) {
        return;
    }

    p->opcode = GD_OPCODE_SPRITE_MOVE;
    p->spriteId = sp->sprite_d;
    p->x = x;
    p->y = y;
}

void gdCmdShowSprite(gd_cmdbuf_t _Nonnull cmdbuf, gd_sprite_t _Nonnull spr, bool isVisible)
{
    struct gd_cmdbuf* cbp = cmdbuf;
    struct gd_sprite* sp = spr;
    struct gd_op_sprite_show* p = _gdAllocCmd(cbp, sizeof(struct gd_op_sprite_show));

    if (p == NULL) {
        return;
    }

    p->opcode = GD_OPCODE_SPRITE_SHOW;
    p->spriteId = sp->sprite_d;
    p->visible = isVisible;
}
