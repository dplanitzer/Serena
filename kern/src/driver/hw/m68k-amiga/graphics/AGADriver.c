// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "AGADriverPriv.h"
#include "video_conf.h"
#include <ext/math.h>
#include <string.h>
#include <handler/IOGraphicsHandler.h>
#include <kpi/process.h>
#include <process/Process.h>

IOCATS_DEF(g_cats, IOVID_FB);


// Creates a graphics driver instance which manages the on-board video hardware.
// We assume that video is turned off at the time this function is called and
// video remains turned off until a screen has been created and is made the
// current screen.
errno_t AGADriver_Create(AGADriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    AGADriverRef self;
    
    try(IODriver_Create(class(AGADriver), g_cats, (IODriverRef*)&self));

    *pOutSelf = self;
    return EOK;

catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

errno_t AGADriver_start(AGADriverRef _Nonnull self)
{
    return gdcInit();
}

void AGADriver_doClose(AGADriverRef _Nonnull _Locked self)
{
    const pid_t pid = Process_GetCurrentId();

    IODriver_Super_DoClose(AGADriver);

    // Free everything that the process has left behind. This matters if the
    // process crashed or was terminated. Note that the resources belong to the
    // process and not to the descriptor.
    // The pools come first: this also takes all commands that haven't been executed
    // yet out of the queues. So no command of the process is executed after this.
    if (pid != PID_KERNELD) {
        gdcLock();
        gdcDestroyCommandBufferPoolsOwnedBy(pid);
        gdcReleaseSpritesOwnedBy(pid);
        gdcUnmapImagesMappedBy(pid);
        gdcDestroyImagesOwnedBy(pid);
        gdcUnlock();
    }
}

errno_t AGADriver_getDFSInfo(AGADriverRef _Nonnull self, IODFSInfo* _Nonnull info)
{
    strcpy(info->name, "gd0");
    info->func = IOGraphicsHandler_Create;
    info->uid = UID_ROOT;
    info->gid = GID_ROOT;
    info->perms = fs_perms_from_octal(0666);

    return EOK;
}


//
// Images
//

errno_t AGADriver_createImage(AGADriverRef _Nonnull self, int width, int height, gd_pixfmt_t pixelFormat, int* _Nonnull pOutId)
{
    gdcLock();
    const errno_t err = gdcCreateImage(Process_GetCurrentId(), width, height, pixelFormat, pOutId);
    gdcUnlock();
    return err;
}

errno_t AGADriver_destroyImage(AGADriverRef _Nonnull self, int id)
{
    gdcLock();
    const errno_t err = gdcDestroyImage(Process_GetCurrentId(), id);
    gdcUnlock();
    return err;
}

errno_t AGADriver_getImageInfo(AGADriverRef _Nonnull self, int id, gd_image_info_t* _Nonnull pOutInfo)
{
    gdcLock();
    const errno_t err = gdcGetImageInfo(Process_GetCurrentId(), id, pOutInfo);
    gdcUnlock();
    return err;
}

errno_t AGADriver_mapImage(AGADriverRef _Nonnull self, int id, int mode, gd_image_data_t* _Nonnull pOutMapping)
{
    gdcLock();
    const errno_t err = gdcMapImage(Process_GetCurrentId(), id, mode, pOutMapping);
    gdcUnlock();
    return err;
}

errno_t AGADriver_unmapImage(AGADriverRef _Nonnull self, int id)
{
    gdcLock();
    const errno_t err = gdcUnmapImage(Process_GetCurrentId(), id);
    gdcUnlock();
    return err;
}


//
// Sprites
//

errno_t AGADriver_acquireSprites(AGADriverRef _Nonnull self, int basePriority, size_t count, int* _Nonnull pOutSpriteIds)
{
    gdcLock();
    const errno_t err = gdcAcquireSprites(Process_GetCurrentId(), basePriority, count, pOutSpriteIds);
    gdcUnlock();
    return err;
}

errno_t AGADriver_releaseSprites(AGADriverRef _Nonnull self, const int* _Nullable spriteIds, size_t count)
{
    gdcLock();
    const errno_t err = gdcReleaseSprites(Process_GetCurrentId(), spriteIds, count);
    gdcUnlock();
    return err;
}

void AGADriver_getSpriteConstraints(AGADriverRef _Nonnull self, gd_sprite_constraints_t* _Nonnull cp)
{
    gdcLock();
    gdcGetSpriteConstraints(cp);
    gdcUnlock();
}

errno_t AGADriver_getSpriteCollisions(AGADriverRef _Nonnull self, unsigned int* _Nonnull pOutCollisions)
{
    gdcLock();
    *pOutCollisions = gdcGetSpriteCollisions(Process_GetCurrentId());
    gdcUnlock();
    return EOK;
}


//
// CLUT
//

errno_t AGADriver_getClut(AGADriverRef _Nonnull self, size_t idx, size_t count, gd_rgb32_t* _Nonnull entries)
{
    gdcLock();
    const errno_t err = gdcGetClut(idx, count, entries);
    gdcUnlock();
    return err;
}

errno_t AGADriver_getClutInfo(AGADriverRef _Nonnull self, gd_clut_info_t* _Nonnull info)
{
    gdcLock();
    const errno_t err = gdcGetClutInfo(info);
    gdcUnlock();
    return err;
}


//
// Display
//

errno_t AGADriver_displayMode(AGADriverRef _Nonnull self, const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op)
{
    gdcLock();
    const errno_t err = gdcDisplayMode(mode, params, op);
    gdcUnlock();
    return err;
}

errno_t AGADriver_getDisplayInfo(AGADriverRef _Nonnull self, int flavor, gd_display_info_ref _Nonnull info)
{
    gdcLock();
    const errno_t err = gdcGetDisplayInfo(flavor, info);
    gdcUnlock();
    return err;
}

errno_t AGADriver_enumDisplayModes(AGADriverRef _Nonnull self, int index, gd_display_mode_t* _Nonnull pOutMode)
{
    gdcLock();
    const errno_t err = gdcEnumDisplayModes(index, pOutMode);
    gdcUnlock();
    return err;
}


//
// Command Buffers
//

errno_t AGADriver_createCommandBufferPool(AGADriverRef _Nonnull self, size_t capacity, size_t byteSize, int flags, int* _Nonnull pOutId)
{
    gdcLock();
    const errno_t err = gdcCreateCommandBufferPool(Process_GetCurrentId(), capacity, byteSize, flags, pOutId);
    gdcUnlock();
    return err;
}

errno_t AGADriver_destroyCommandBufferPool(AGADriverRef _Nonnull self, int id)
{
    gdcLock();
    const errno_t err = gdcDestroyCommandBufferPool(Process_GetCurrentId(), id);
    gdcUnlock();
    return err;
}

errno_t AGADriver_acquireCommandBuffer(AGADriverRef _Nonnull self, int poolId, int flags, gd_cmdbuf_desc_t* _Nonnull pOutDesc)
{
    gdcLock();
    const errno_t err = gdcAcquireCommandBuffer(Process_GetCurrentId(), poolId, flags, pOutDesc);
    gdcUnlock();
    return err;
}

errno_t AGADriver_releaseCommandBuffer(AGADriverRef _Nonnull self, int poolId, int index)
{
    gdcLock();
    const errno_t err = gdcReleaseCommandBuffer(Process_GetCurrentId(), poolId, index);
    gdcUnlock();
    return err;
}

errno_t AGADriver_submitCommandBuffer(AGADriverRef _Nonnull self, int queue_id, int poolId, int index)
{
    gdcLock();
    const errno_t err = gdcSubmitCommandBuffer(Process_GetCurrentId(), queue_id, poolId, index);
    gdcUnlock();
    return err;
}

errno_t AGADriver_waitQueue(AGADriverRef _Nonnull self, int queue_id)
{
    gdcLock();
    const errno_t err = gdcWaitQueue(Process_GetCurrentId(), queue_id);
    gdcUnlock();
    return err;
}

errno_t AGADriver_drainQueue(AGADriverRef _Nonnull self, int queue_id)
{
    gdcLock();
    const errno_t err = gdcDrainQueue(Process_GetCurrentId(), queue_id);
    gdcUnlock();
    return err;
}

void AGADriver_getBlitConstraints(AGADriverRef _Nonnull self, gd_blit_constraints_t* _Nonnull cp)
{
    gdcLock();
    gdcGetBlitConstraints(cp);
    gdcUnlock();
}


class_func_defs(AGADriver, IOGraphicsDriver,
override_func_def(start, AGADriver, IODriver)
override_func_def(doClose, AGADriver, IODriver)
override_func_def(getDFSInfo, AGADriver, IODriver)
override_func_def(createImage, AGADriver, IOGraphicsDriver)
override_func_def(destroyImage, AGADriver, IOGraphicsDriver)
override_func_def(getImageInfo, AGADriver, IOGraphicsDriver)
override_func_def(mapImage, AGADriver, IOGraphicsDriver)
override_func_def(unmapImage, AGADriver, IOGraphicsDriver)
override_func_def(acquireSprites, AGADriver, IOGraphicsDriver)
override_func_def(releaseSprites, AGADriver, IOGraphicsDriver)
override_func_def(getSpriteConstraints, AGADriver, IOGraphicsDriver)
override_func_def(getSpriteCollisions, AGADriver, IOGraphicsDriver)
override_func_def(createCommandBufferPool, AGADriver, IOGraphicsDriver)
override_func_def(destroyCommandBufferPool, AGADriver, IOGraphicsDriver)
override_func_def(acquireCommandBuffer, AGADriver, IOGraphicsDriver)
override_func_def(releaseCommandBuffer, AGADriver, IOGraphicsDriver)
override_func_def(submitCommandBuffer, AGADriver, IOGraphicsDriver)
override_func_def(waitQueue, AGADriver, IOGraphicsDriver)
override_func_def(drainQueue, AGADriver, IOGraphicsDriver)
override_func_def(getBlitConstraints, AGADriver, IOGraphicsDriver)
override_func_def(getClut, AGADriver, IOGraphicsDriver)
override_func_def(getClutInfo, AGADriver, IOGraphicsDriver)
override_func_def(displayMode, AGADriver, IOGraphicsDriver)
override_func_def(getDisplayInfo, AGADriver, IOGraphicsDriver)
override_func_def(enumDisplayModes, AGADriver, IOGraphicsDriver)
);
