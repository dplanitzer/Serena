// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_SPRITE_H
#define _GD_SPRITE_H 1

#include <gd/types.h>

// Acquires 'count' sprites and returns them in 'pOutSprites', which must have
// 'count' entries. All entries are set to NULL on failure. Returns 0 on success
// and -1 with errno set on failure.
extern int gdAcquireSprites(gd_device_t _Nonnull device, int basePriority, size_t count, gd_sprite_t _Nullable * _Nonnull pOutSprites);
extern void gdReleaseSprites(gd_sprite_t _Nullable * _Nonnull sprites, size_t count);

// Acquires a single sprite with priority 'priority'. Returns NULL with errno set
// on failure.
extern gd_sprite_t _Nullable gdAcquireSprite(gd_device_t _Nonnull device, int priority);
extern void gdReleaseSprite(gd_sprite_t _Nullable sprite);

// Returns 0 on success and -1 with errno set on failure.
extern int gdGetSpriteConstraints(gd_device_t _Nonnull device, gd_sprite_constraints_t* _Nonnull constraints);

// Returns the collisions of all frames since the last call: a combination of GD_COLLISION_XXX
// bits. The driver looks at the hardware once per frame. So a slow application doesn't miss a
// collision. The collisions of a frame are available when the next one starts.
// You only get collisions after you have set a mode with gdCmdSetCollisionMode(), and only
// those of sprite pairs in which you own a sprite. The hardware doesn't tell which one of the
// two sprites it was.
// Returns 0 on success and -1 with errno set on failure.
extern int gdGetSpriteCollisions(gd_device_t _Nonnull device, unsigned int* _Nonnull pOutCollisions);

#endif /* _GD_SPRITE_H */
