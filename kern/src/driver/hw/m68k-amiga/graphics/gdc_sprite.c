// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <ext/math.h>
#include <kern/kalloc.h>
#include <kpi/hid.h>


sprite_channel_t    g_sprite[SPRITE_COUNT];
uint16_t* _Nonnull  g_null_sprite_data;


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Sprites
////////////////////////////////////////////////////////////////////////////////

int _gdcGetSpriteXShift(void)
{
    if (g_is_aga) {
        return 0;
    }
    else {
        return g_cur_video_config->hSprScale;
    }
}

// Calculates the sprxpos and sprxctl control words for the image and position of the
// sprite. Called from the interrupt context.
uint32_t _calc_sprite_ctl(const sprite_channel_t* _Nonnull self)
{
    const uint16_t h = _gdcGetImageHeight(self->image);
    const video_conf_t * vc = g_cur_video_config;
    // In units of a quarter of a 320 pixel
    const int sprX = ((vc->hSprOrigin - 1) << 2) + self->x * (4 >> vc->hSprScale);
    const int16_t sprY = vc->vSprOrigin + (self->y >> vc->vSprScale);
    uint16_t x = __max(__min(sprX, (MAX_SPRITE_HPOS << 2) + 3), 0);
    uint16_t y = __max(__min(sprY, MAX_SPRITE_VPOS), 0);
    uint16_t ye = y + h;

    if (ye > MAX_SPRITE_VPOS || ye < y) {
        ye = MAX_SPRITE_VPOS;
        y = ye - h;
    }

    if (!g_is_aga) {
        // The bits for the exact position don't exist
        x &= ~3;
    }

    const uint32_t hw = ((y & 0x00ff) << 8) | ((x >> 3) & 0x00ff);
    const uint32_t lw = ((ye & 0x00ff) << 8) | (((y >> 8) & 0x0001) << 2) | (((ye >> 8) & 0x0001) << 1) | ((x >> 2) & 0x0001)
                        | ((x & 0x0003) << 3);

    return (hw << 16) | lw;
}

uint32_t _gdcGetSpritePointer(const sprite_channel_t* _Nonnull self)
{
    return (self->image && self->isVisible) ? (uint32_t)_gdcGetImagePlane(self->image, 0) : (uint32_t)g_null_sprite_data;
}

static sprite_channel_t* _Nullable _sprite_channel_for_id(pid_t pid, int id)
{
    if (id >= 0 && id < SPRITE_COUNT) {
        sprite_channel_t* p = &g_sprite[id];

        if (p->ownerPid == pid) {
            return p;
        }
    }

    return NULL;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Sprite API
////////////////////////////////////////////////////////////////////////////////

errno_t gdcAcquireSprites(pid_t pid, int basePriority, size_t count, int* _Nonnull pOutSpriteIds)
{
    int ids[SPRITE_COUNT];
    size_t alloced_count = 0;

    if (count == 0) {
        return EOK;
    }

    // Requests for more sprites than the hardware has, or for priorities
    // beyond the last sprite can never succeed
    if (count > SPRITE_COUNT || basePriority >= SPRITE_COUNT
        || (basePriority >= 0 && count > (size_t)(SPRITE_COUNT - basePriority))) {
        return EINVAL;
    }


    if (basePriority >= 0) {
        for (int i = basePriority; alloced_count < count && g_sprite[i].ownerPid == 0; i++) {
            ids[alloced_count++] = i;
        }
    }
    else {
        for (int i = 0; i < SPRITE_COUNT && alloced_count < count; i++) {
            if (g_sprite[i].ownerPid == 0) {
                ids[alloced_count++] = i;
            }
        }
    }

    if (alloced_count < count) {
        return EAGAIN;
    }


    for (size_t i = 0; i < count; i++) {
        g_sprite[ids[i]].ownerPid = pid;
        pOutSpriteIds[i] = ids[i];
    }

    return EOK;
}

// The sprite is available right away. It disappears from the screen on the next vertical
// blank and its image is released after that.
static void _release_sprite(sprite_channel_t* _Nonnull scp)
{
    scp->ownerPid = 0;
    _gdcResetSprite(scp->id);
}

errno_t gdcReleaseSprites(pid_t pid, const int* _Nullable spriteIds, size_t count)
{
    if (spriteIds) {
        for (size_t i = 0; i < count; i++) {
            sprite_channel_t* scp = _sprite_channel_for_id(pid, spriteIds[i]);

            if (scp) {
                _release_sprite(scp);
            }
        }
    }
    else {
        gdcReleaseSpritesOwnedBy(pid);
    }

    return EOK;
}

void gdcReleaseSpritesOwnedBy(pid_t pid)
{
    for (int i = 0; i < SPRITE_COUNT; i++) {
        if (g_sprite[i].ownerPid == pid) {
            _release_sprite(&g_sprite[i]);
        }
    }
    _gdcStopCollisions(pid);
}

void gdcGetSpriteConstraints(gd_sprite_constraints_t* _Nonnull cp)
{
    cp->minWidth = 1;
    cp->maxWidth = _gdcGetMaxSpriteWidth();
    cp->minHeight = 1;
    cp->maxHeight = 256;
    cp->maxPriority = 7;
    cp->xShift = _gdcGetSpriteXShift();
    cp->yShift = g_cur_video_config->vSprScale;
}

unsigned int gdcGetSpriteCollisions(pid_t pid)
{
    // The collisions that a pair of sprites is part of
    static const uint16_t pair_mask[SPRITE_COUNT / 2] = {
        CLXDATF_PF1SPR0 | CLXDATF_PF2SPR0 | CLXDATF_SPR0SPR2 | CLXDATF_SPR0SPR4 | CLXDATF_SPR0SPR6,
        CLXDATF_PF1SPR2 | CLXDATF_PF2SPR2 | CLXDATF_SPR0SPR2 | CLXDATF_SPR2SPR4 | CLXDATF_SPR2SPR6,
        CLXDATF_PF1SPR4 | CLXDATF_PF2SPR4 | CLXDATF_SPR0SPR4 | CLXDATF_SPR2SPR4 | CLXDATF_SPR4SPR6,
        CLXDATF_PF1SPR6 | CLXDATF_PF2SPR6 | CLXDATF_SPR0SPR6 | CLXDATF_SPR2SPR6 | CLXDATF_SPR4SPR6
    };
    unsigned int mask = 0;

    for (int i = 0; i < SPRITE_COUNT; i++) {
        if (g_sprite[i].ownerPid == pid) {
            mask |= CLXDATF_PF1PF2 | pair_mask[i >> 1];
        }
    }

    return _gdcTakeCollisions(pid) & mask;
}
