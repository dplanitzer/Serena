// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GDC_H
#define _GDC_H

#include <stdbool.h>
#include <stdint.h>
#include <driver/hid/IOHIDDisplay.h>
#include <kern/errno.h>
#include <kpi/gd_core.h>
#include <sched/mtx.h>
#include <sched/vcpu.h>

struct image;

extern errno_t gdcInit(void);
extern mtx_t gdc_mtx;


#define gdcLock() \
mtx_lock(&gdc_mtx)

#define gdcUnlock() \
mtx_unlock(&gdc_mtx)


// Images
// May drop the gdc lock while it waits for memory
extern errno_t gdcCreateImage(pid_t pid, int width, int height, gd_pixfmt_t pixelFormat, int* _Nonnull pOutId);
extern errno_t gdcDestroyImage(pid_t pid, int id);
extern void gdcDestroyImagesOwnedBy(pid_t pid);
extern void gdcUnmapImagesMappedBy(pid_t pid);
extern errno_t gdcGetImageInfo(pid_t pid, int id, gd_image_info_t* _Nonnull pOutInfo);
extern errno_t gdcMapImage(pid_t pid, int id, int mode, gd_image_data_t* _Nonnull pOutMapping);
extern errno_t gdcUnmapImage(pid_t pid, int id);

extern errno_t _gdcCreateImage(pid_t pid, int width, int height, gd_pixfmt_t pixelFormat, struct image* _Nullable * _Nonnull pOutSelf);
extern void _gdcClearPixels(struct image* _Nonnull self);


// Sprites
extern errno_t gdcAcquireSprites(pid_t pid, int basePriority, size_t count, int* _Nonnull pOutSpriteIds);
extern errno_t gdcReleaseSprites(pid_t pid, const int* _Nullable spriteIds, size_t count);
extern void gdcReleaseSpritesOwnedBy(pid_t pid);
extern void gdcGetSpriteConstraints(gd_sprite_constraints_t* _Nonnull cp);
extern unsigned int gdcGetSpriteCollisions(pid_t pid);


// Command Buffers
extern errno_t gdcCreateCommandBufferPool(pid_t pid, size_t capacity, size_t byteSize, int flags, int* _Nonnull pOutId);
// Drop the gdc lock while they are waiting for a running blit
extern errno_t gdcDestroyCommandBufferPool(pid_t pid, int id);
extern void gdcDestroyCommandBufferPoolsOwnedBy(pid_t pid);
// Drops the gdc lock while it is waiting for a command buffer
extern errno_t gdcAcquireCommandBuffer(pid_t pid, int poolId, int flags, gd_cmdbuf_desc_t* _Nonnull pOutDesc);
extern errno_t gdcReleaseCommandBuffer(pid_t pid, int poolId, int index);
extern errno_t gdcSubmitCommandBuffer(pid_t pid, int queue_id, int poolId, int index);
// Drop the gdc lock while they are waiting
extern errno_t gdcWaitQueue(pid_t pid, int queue_id);
extern errno_t gdcDrainQueue(pid_t pid, int queue_id);
extern void gdcGetBlitConstraints(gd_blit_constraints_t* _Nonnull cp);


// CLUT
extern errno_t gdcGetClut(size_t idx, size_t count, gd_rgb32_t* _Nonnull entries);
extern errno_t gdcGetClutInfo(gd_clut_info_t* _Nonnull info);


// Display
extern errno_t gdcDisplayMode(const gd_display_mode_t* _Nonnull mode, const gd_display_params_t* _Nullable params, int op);
extern errno_t gdcGetDisplayInfo(int flavor, gd_display_info_ref _Nonnull info);
extern errno_t gdcEnumDisplayModes(int index, gd_display_mode_t* _Nonnull pOutMode);
extern void gdcSetDisplayChangeSignal(vcpu_t _Nullable vp, int signo);
extern void gdcSetLightPenEnabled(bool enabled);
extern void gdcConvertBeamToScreen(int16_t* _Nonnull x, int16_t* _Nonnull y, bool isLongFrame);

// Provides direct access to the front buffer. Returns false if there is none. Only
// meant to be used by the fatal error path. It takes the front buffer away from
// whoever has mapped it and stops the blitter.
extern bool gdcGetFrontBuffer(gd_image_data_t* _Nonnull pOutData, int* _Nonnull pOutWidth, int* _Nonnull pOutHeight);


// Cursor
extern void gdcGetCursorConstraints(IOHIDCursorConstraints* _Nonnull cp);
extern errno_t gdcSetCursor(const IOHIDCursor* _Nullable cursor);
extern void gdcUpdateCursor(int16_t x, int16_t y, unsigned int flags);

#endif /* _GDC_H */
