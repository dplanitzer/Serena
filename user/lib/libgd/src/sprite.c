// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/sprite.h>
#include <errno.h>
#include <stdlib.h>

#define MAX_SPRITE_COUNT    8

int gdAcquireSprites(gd_device_t _Nonnull device, int basePriority, size_t count, gd_sprite_t _Nullable * _Nonnull pOutSprites)
{
    struct gd_device* dp = device;
    int sprite_ids[MAX_SPRITE_COUNT];

    // All entries are NULL if we fail for whatever reason
    for (size_t i = 0 ; i < count; i++) {
        pOutSprites[i] = NULL;
    }

    if (count == 0) {
        return 0;
    }
    if (count > MAX_SPRITE_COUNT) {    //XX define per-platform constant or so
        errno = EINVAL;
        return -1;
    }


    if (fd_cntl(dp->fd, GDC_ACQUIRE_SPRITES, basePriority, count, &sprite_ids[0]) < 0) {
        return -1;
    }


    for (size_t i = 0; i < count; i++) {
        struct gd_sprite* sp = calloc(1, sizeof(struct gd_sprite));

        if (sp == NULL) {
            // Undo everything: free the sprite objects created so far and
            // release all sprites that the driver has handed out to us
            for (size_t j = 0; j < i; j++) {
                free(pOutSprites[j]);
                pOutSprites[j] = NULL;
            }
            fd_cntl(dp->fd, GDC_RELEASE_SPRITES, &sprite_ids[0], count);
            errno = ENOMEM;
            return -1;
        }

        sp->dev_d = dp->fd;
        sp->sprite_d = sprite_ids[i];
        pOutSprites[i] = sp;
    }

    return 0;
}

void gdReleaseSprites(gd_sprite_t _Nullable * _Nonnull sprites, size_t count)
{
    struct gd_sprite** sp = (struct gd_sprite**)sprites;

    for (size_t i = 0; i < count; i++) {
        if (sp[i]) {
            fd_cntl(sp[i]->dev_d, GDC_RELEASE_SPRITES, &(sp[i]->sprite_d), (size_t)1);
            free(sp[i]);
        }
    }
}


gd_sprite_t _Nullable gdAcquireSprite(gd_device_t _Nonnull device, int priority)
{
    struct gd_device* dp = device;
    int sprite_id[1];

    if (fd_cntl(dp->fd, GDC_ACQUIRE_SPRITES, priority, (size_t)1, &sprite_id[0]) < 0) {
        return NULL;
    }


    struct gd_sprite* sp = calloc(1, sizeof(struct gd_sprite));
    if (sp == NULL) {
        fd_cntl(dp->fd, GDC_RELEASE_SPRITES, &sprite_id[0], (size_t)1);
        errno = ENOMEM;
        return NULL;
    }

    sp->dev_d = dp->fd;
    sp->sprite_d = sprite_id[0];

    return sp;
}

void gdReleaseSprite(gd_sprite_t _Nullable sprite)
{
    struct gd_sprite* sp = sprite;

    if (sp) {
        fd_cntl(sp->dev_d, GDC_RELEASE_SPRITES, &sp->sprite_d, (size_t)1);
        free(sp);
    }
}


int gdGetSpriteConstraints(gd_device_t _Nonnull device, gd_sprite_constraints_t* _Nonnull constraints)
{
    struct gd_device* dp = device;

    return fd_cntl(dp->fd, GDC_SPRITE_CONSTRAINTS, constraints);
}

int gdGetSpriteCollisions(gd_device_t _Nonnull device, unsigned int* _Nonnull pOutCollisions)
{
    struct gd_device* dp = device;

    return fd_cntl(dp->fd, GDC_GET_SPRITE_COLLISIONS, pOutCollisions);
}
