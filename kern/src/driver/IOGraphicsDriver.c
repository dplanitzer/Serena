// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IOGraphicsDriver.h"
#include <string.h>


bool IOGraphicsDriver_isExclusive(IOGraphicsDriverRef _Nonnull self)
{
    return false;
}



//
// Images
//

errno_t IOGraphicsDriver_createImage(IOGraphicsDriverRef _Nonnull self, int width, int height, gd_pixfmt_t pixelFormat, int* _Nonnull pOutId)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_destroyImage(IOGraphicsDriverRef _Nonnull self, int id)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_getImageInfo(IOGraphicsDriverRef _Nonnull self, int id, gd_image_info_t* _Nonnull pOutInfo)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_mapImage(IOGraphicsDriverRef _Nonnull self, int id, int mode, gd_image_data_t* _Nonnull pOutMapping)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_unmapImage(IOGraphicsDriverRef _Nonnull self, int id)
{
    return ENOTSUP;
}


//
// Sprites
//

errno_t IOGraphicsDriver_acquireSprites(IOGraphicsDriverRef _Nonnull self, int basePriority, size_t count, int* _Nonnull pOutSpriteIds)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_releaseSprites(IOGraphicsDriverRef _Nonnull self, const int* _Nullable spriteIds, size_t count)
{
    return ENOTSUP;
}

void IOGraphicsDriver_getSpriteConstraints(IOGraphicsDriverRef _Nonnull self, gd_sprite_constraints_t* _Nonnull cp)
{
    memset(cp, 0, sizeof(gd_sprite_constraints_t));
}

errno_t IOGraphicsDriver_getSpriteCollisions(IOGraphicsDriverRef _Nonnull self, unsigned int* _Nonnull pOutCollisions)
{
    return ENOTSUP;
}


//
// CLUT
//

errno_t IOGraphicsDriver_getClut(IOGraphicsDriverRef _Nonnull self, size_t idx, size_t count, gd_rgb32_t* _Nonnull entries)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_getClutInfo(IOGraphicsDriverRef _Nonnull self, gd_clut_info_t* _Nonnull info)
{
    return ENOTSUP;
}


//
// Display
//

errno_t IOGraphicsDriver_displayMode(IOGraphicsDriverRef _Nonnull self, const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_getDisplayInfo(IOGraphicsDriverRef _Nonnull self, int flavor, gd_display_info_ref _Nonnull info)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_enumDisplayModes(IOGraphicsDriverRef _Nonnull self, int index, gd_display_mode_t* _Nonnull pOutMode)
{
    return ENOTSUP;
}


//
// Command Buffers
//

errno_t IOGraphicsDriver_createCommandBufferPool(IOGraphicsDriverRef _Nonnull self, size_t capacity, size_t byteSize, int flags, int* _Nonnull pOutId)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_destroyCommandBufferPool(IOGraphicsDriverRef _Nonnull self, int id)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_acquireCommandBuffer(IOGraphicsDriverRef _Nonnull self, int poolId, int flags, gd_cmdbuf_desc_t* _Nonnull pOutDesc)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_releaseCommandBuffer(IOGraphicsDriverRef _Nonnull self, int poolId, int index)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_submitCommandBuffer(IOGraphicsDriverRef _Nonnull self, int queue_id, int poolId, int index)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_waitQueue(IOGraphicsDriverRef _Nonnull self, int queue_id)
{
    return ENOTSUP;
}

errno_t IOGraphicsDriver_drainQueue(IOGraphicsDriverRef _Nonnull self, int queue_id)
{
    return ENOTSUP;
}

void IOGraphicsDriver_getBlitConstraints(IOGraphicsDriverRef _Nonnull self, gd_blit_constraints_t* _Nonnull cp)
{
    memset(cp, 0, sizeof(gd_blit_constraints_t));
}


class_func_defs(IOGraphicsDriver, IODriver,
override_func_def(isExclusive, IOGraphicsDriver, IODriver)
func_def(createImage, IOGraphicsDriver)
func_def(destroyImage, IOGraphicsDriver)
func_def(getImageInfo, IOGraphicsDriver)
func_def(mapImage, IOGraphicsDriver)
func_def(unmapImage, IOGraphicsDriver)
func_def(acquireSprites, IOGraphicsDriver)
func_def(releaseSprites, IOGraphicsDriver)
func_def(getSpriteConstraints, IOGraphicsDriver)
func_def(getSpriteCollisions, IOGraphicsDriver)
func_def(createCommandBufferPool, IOGraphicsDriver)
func_def(destroyCommandBufferPool, IOGraphicsDriver)
func_def(acquireCommandBuffer, IOGraphicsDriver)
func_def(releaseCommandBuffer, IOGraphicsDriver)
func_def(submitCommandBuffer, IOGraphicsDriver)
func_def(waitQueue, IOGraphicsDriver)
func_def(drainQueue, IOGraphicsDriver)
func_def(getBlitConstraints, IOGraphicsDriver)
func_def(getClut, IOGraphicsDriver)
func_def(getClutInfo, IOGraphicsDriver)
func_def(displayMode, IOGraphicsDriver)
func_def(getDisplayInfo, IOGraphicsDriver)
func_def(enumDisplayModes, IOGraphicsDriver)
);
