//
//  gd/sprite.h
//  libgd
//
//  Created by Dietmar Planitzer on 8/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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

#endif /* _GD_SPRITE_H */
