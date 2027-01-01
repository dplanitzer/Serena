// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IOGraphicsDriver_h_h
#define IOGraphicsDriver_h_h

#include <driver/IODriver.h>
#include <kpi/gd_core.h>


open_class(IOGraphicsDriver, IODriver,
);
open_class_funcs(IOGraphicsDriver, IODriver,

    //
    // Image
    //

    errno_t (*createImage)(void* _Nonnull self, int width, int height, gd_pixfmt_t pixelFormat, int* _Nonnull pOutId);
    errno_t (*destroyImage)(void* _Nonnull self, int id);
    errno_t (*getImageInfo)(void* _Nonnull self, int id, gd_image_info_t* _Nonnull pOutInfo);
    errno_t (*mapImage)(void* _Nonnull self, int id, int mode, gd_image_data_t* _Nonnull pOutMapping);
    errno_t (*unmapImage)(void* _Nonnull self, int id);


    //
    // Sprites
    //

    errno_t (*acquireSprites)(void* _Nonnull self, int basePriority, size_t count, int* _Nonnull pOutSpriteIds);
    errno_t (*releaseSprites)(void* _Nonnull self, const int* _Nullable spriteIds, size_t count);
    void (*getSpriteConstraints)(void* _Nonnull self, gd_sprite_constraints_t* _Nonnull cp);
    errno_t (*getSpriteCollisions)(void* _Nonnull self, unsigned int* _Nonnull pOutCollisions);


    //
    // Command Buffers
    //

    errno_t (*createCommandBufferPool)(void* _Nonnull self, size_t capacity, size_t byteSize, int flags, int* _Nonnull pOutId);
    errno_t (*destroyCommandBufferPool)(void* _Nonnull self, int id);
    errno_t (*acquireCommandBuffer)(void* _Nonnull self, int poolId, int flags, gd_cmdbuf_desc_t* _Nonnull pOutDesc);
    errno_t (*releaseCommandBuffer)(void* _Nonnull self, int poolId, int index);
    errno_t (*submitCommandBuffer)(void* _Nonnull self, int queue_id, int poolId, int index);
    errno_t (*waitQueue)(void* _Nonnull self, int queue_id);
    errno_t (*drainQueue)(void* _Nonnull self, int queue_id);
    void (*getBlitConstraints)(void* _Nonnull self, gd_blit_constraints_t* _Nonnull cp);


    //
    // CLUT
    //

    errno_t (*getClut)(void* _Nonnull self, size_t idx, size_t count, gd_rgb32_t* _Nonnull entries);
    errno_t (*getClutInfo)(void* _Nonnull self, gd_clut_info_t* _Nonnull info);


    //
    // Display
    //

    errno_t (*displayMode)(void* _Nonnull self, const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op);
    errno_t (*getDisplayInfo)(void* _Nonnull self, int flavor, gd_display_info_ref _Nonnull info);
    errno_t (*enumDisplayModes)(void* _Nonnull self, int index, gd_display_mode_t* _Nonnull pOutMode);
);


// Images
#define IOGraphicsDriver_CreateImage(__self, __width, __height, __pixelFormat, __pOutId) \
invoke_n(createImage, IOGraphicsDriver, __self, __width, __height, __pixelFormat, __pOutId)

#define IOGraphicsDriver_DestroyImage(__self, __id) \
invoke_n(destroyImage, IOGraphicsDriver, __self, __id)

#define IOGraphicsDriver_GetImageInfo(__self, __id, __pOutInfo) \
invoke_n(getImageInfo, IOGraphicsDriver, __self, __id, __pOutInfo)

#define IOGraphicsDriver_MapImage(__self, __id, __mode, __pOutMapping) \
invoke_n(mapImage, IOGraphicsDriver, __self, __id, __mode, __pOutMapping)

#define IOGraphicsDriver_UnmapImage(__self, __id) \
invoke_n(unmapImage, IOGraphicsDriver, __self, __id)


// Sprites
#define IOGraphicsDriver_AcquireSprites(__self, __basePriority, __count, __pOutSpriteIds) \
invoke_n(acquireSprites, IOGraphicsDriver, __self, __basePriority, __count, __pOutSpriteIds)

#define IOGraphicsDriver_ReleaseSprites(__self, __spriteIds, __count) \
invoke_n(releaseSprites, IOGraphicsDriver, __self, __spriteIds, __count)

#define IOGraphicsDriver_GetSpriteConstraints(__self, __cp) \
invoke_n(getSpriteConstraints, IOGraphicsDriver, __self, __cp)

#define IOGraphicsDriver_GetSpriteCollisions(__self, __pOutCollisions) \
invoke_n(getSpriteCollisions, IOGraphicsDriver, __self, __pOutCollisions)


// Command buffers
#define IOGraphicsDriver_CreateCommandBufferPool(__self, __capacity, __byteSize, __flags, __pOutId) \
invoke_n(createCommandBufferPool, IOGraphicsDriver, __self, __capacity, __byteSize, __flags, __pOutId)

#define IOGraphicsDriver_DestroyCommandBufferPool(__self, __id) \
invoke_n(destroyCommandBufferPool, IOGraphicsDriver, __self, __id)

#define IOGraphicsDriver_AcquireCommandBuffer(__self, __poolId, __flags, __pOutDesc) \
invoke_n(acquireCommandBuffer, IOGraphicsDriver, __self, __poolId, __flags, __pOutDesc)

#define IOGraphicsDriver_ReleaseCommandBuffer(__self, __poolId, __index) \
invoke_n(releaseCommandBuffer, IOGraphicsDriver, __self, __poolId, __index)

#define IOGraphicsDriver_SubmitCommandBuffer(__self, __queue_id, __poolId, __index) \
invoke_n(submitCommandBuffer, IOGraphicsDriver, __self, __queue_id, __poolId, __index)

#define IOGraphicsDriver_WaitQueue(__self, __queue_id) \
invoke_n(waitQueue, IOGraphicsDriver, __self, __queue_id)

#define IOGraphicsDriver_DrainQueue(__self, __queue_id) \
invoke_n(drainQueue, IOGraphicsDriver, __self, __queue_id)

#define IOGraphicsDriver_GetBlitConstraints(__self, __cp) \
invoke_n(getBlitConstraints, IOGraphicsDriver, __self, __cp)


// CLUT
#define IOGraphicsDriver_GetClut(__self, __idx, __count, __entries) \
invoke_n(getClut, IOGraphicsDriver, __self, __idx, __count, __entries)

#define IOGraphicsDriver_GetClutInfo(__self, __info) \
invoke_n(getClutInfo, IOGraphicsDriver, __self, __info)


// Display
#define IOGraphicsDriver_DisplayMode(__self, __mode, __params, __op) \
invoke_n(displayMode, IOGraphicsDriver, __self, __mode, __params, __op)

#define IOGraphicsDriver_GetDisplayInfo(__self, __flavor, __info) \
invoke_n(getDisplayInfo, IOGraphicsDriver, __self, __flavor, __info)

#define IOGraphicsDriver_EnumDisplayModes(__self, __index, __pOutMode) \
invoke_n(enumDisplayModes, IOGraphicsDriver, __self, __index, __pOutMode)


#endif /* IOGraphicsDriver_h */
