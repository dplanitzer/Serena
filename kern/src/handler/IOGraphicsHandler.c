// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IOGraphicsHandler.h"
#include <driver/IOGraphicsDriver.h>
#include <kpi/fd.h>


errno_t IOGraphicsHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    return IODriverHandler_Create(class(IOGraphicsHandler), FD_TYPE_DEV, ip, flags, pOutHandler);
}

errno_t IOGraphicsHandler_control(struct IOGraphicsHandler* _Nonnull self, int cmd, va_list ap, int* _Nonnull pOutResult)
{
    AGADriverRef drv = IODriverHandler_GetDriver(self);

    switch (cmd) {
        //
        // Image
        //

        case GDC_CREATE_IMAGE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int width = va_arg(ap, int);
            const int height = va_arg(ap, int);
            const gd_pixfmt_t fmt = va_arg(ap, gd_pixfmt_t);

            return IOGraphicsDriver_CreateImage(drv, width, height, fmt, pOutResult);
        }

        case GDC_DESTROY_IMAGE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            int img_id = va_arg(ap, int);

            return IOGraphicsDriver_DestroyImage(drv, img_id);
        }

        case GDC_GET_IMAGE_INFO: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            int img_id = va_arg(ap, int);
            gd_image_info_t* si = va_arg(ap, gd_image_info_t*);

            return IOGraphicsDriver_GetImageInfo(drv, img_id, si);
        }

        case GDC_MAP_IMAGE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            int img_id = va_arg(ap, int);
            int mode = va_arg(ap, int);
            gd_image_data_t* sm = va_arg(ap, gd_image_data_t*);

            // A read-only mapping requires read access and a read-write mapping
            // requires read and write access
            fd_flags_t accessNeeded;
            switch (mode) {
                case GD_MAP_RDONLY: accessNeeded = O_RDONLY; break;
                case GD_MAP_RW:     accessNeeded = O_RDWR; break;
                default:            return EINVAL;
            }
            if ((Handler_GetFlags(self) & accessNeeded) != accessNeeded) {
                return EBADF;
            }

            return IOGraphicsDriver_MapImage(drv, img_id, mode, sm);
        }

        case GDC_UNMAP_IMAGE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int img_id = va_arg(ap, int);

            return IOGraphicsDriver_UnmapImage(drv, img_id);
        }


        //
        // Command Buffers
        //

        case GDC_CREATE_CMDPOOL: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const size_t capacity = va_arg(ap, size_t);
            const size_t byteSize = va_arg(ap, size_t);
            const int flags = va_arg(ap, int);

            return IOGraphicsDriver_CreateCommandBufferPool(drv, capacity, byteSize, flags, pOutResult);
        }

        case GDC_DESTROY_CMDPOOL: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int pool_id = va_arg(ap, int);

            return IOGraphicsDriver_DestroyCommandBufferPool(drv, pool_id);
        }

        case GDC_ACQUIRE_CMDBUF: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int pool_id = va_arg(ap, int);
            const int flags = va_arg(ap, int);
            gd_cmdbuf_desc_t* desc = va_arg(ap, gd_cmdbuf_desc_t*);

            return IOGraphicsDriver_AcquireCommandBuffer(drv, pool_id, flags, desc);
        }

        case GDC_RELEASE_CMDBUF: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int pool_id = va_arg(ap, int);
            const int index = va_arg(ap, int);

            return IOGraphicsDriver_ReleaseCommandBuffer(drv, pool_id, index);
        }

        case GDC_SUBMIT_CMDBUF: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int queue_id = va_arg(ap, int);
            const int pool_id = va_arg(ap, int);
            const int index = va_arg(ap, int);

            return IOGraphicsDriver_SubmitCommandBuffer(drv, queue_id, pool_id, index);
        }

        case GDC_WAIT_QUEUE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int queue_id = va_arg(ap, int);

            return IOGraphicsDriver_WaitQueue(drv, queue_id);
        }

        case GDC_DRAIN_QUEUE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int queue_id = va_arg(ap, int);

            return IOGraphicsDriver_DrainQueue(drv, queue_id);
        }

        case GDC_GET_BLIT_CONSTRAINTS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            gd_blit_constraints_t* cp = va_arg(ap, gd_blit_constraints_t*);

            IOGraphicsDriver_GetBlitConstraints(drv, cp);
            return EOK;
        }


        //
        // Sprites
        //

        case GDC_ACQUIRE_SPRITES: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            int basePri = va_arg(ap, int);
            size_t count = va_arg(ap, size_t);
            int* pOutSpriteIds = va_arg(ap, int*);

            return IOGraphicsDriver_AcquireSprites(drv, basePri, count, pOutSpriteIds);
        }

        case GDC_RELEASE_SPRITES: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int* spriteIds = va_arg(ap, const int*);
            size_t count = va_arg(ap, size_t);

            return IOGraphicsDriver_ReleaseSprites(drv, spriteIds, count);
        }

        case GDC_SPRITE_CONSTRAINTS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            gd_sprite_constraints_t* cp = va_arg(ap, gd_sprite_constraints_t*);

            IOGraphicsDriver_GetSpriteConstraints(drv, cp);
            return EOK;
        }

        case GDC_GET_SPRITE_COLLISIONS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            unsigned int* pOutCollisions = va_arg(ap, unsigned int*);

            return IOGraphicsDriver_GetSpriteCollisions(drv, pOutCollisions);
        }


        //
        // CLUT
        //

        case GDC_GET_CLUT: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const size_t idx = va_arg(ap, size_t);
            const size_t count = va_arg(ap, size_t);
            gd_rgb32_t* entries = va_arg(ap, gd_rgb32_t*);

            return IOGraphicsDriver_GetClut(drv, idx, count, entries);
        }

        case GDC_GET_CLUT_INFO: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            gd_clut_info_t* info = va_arg(ap, gd_clut_info_t*);

            return IOGraphicsDriver_GetClutInfo(drv, info);
        }


        //
        // Display
        //

        case GDC_DISPLAY_MODE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const gd_display_mode_t* mode = va_arg(ap, const gd_display_mode_t*);
            const gd_display_params_t* params = va_arg(ap, const gd_display_params_t*);
            const int op = va_arg(ap, int);

            return IOGraphicsDriver_DisplayMode(drv, mode, params, op);
        }

        case GDC_GET_DISPLAY_INFO: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int flavor = va_arg(ap, int);
            gd_display_info_ref info = va_arg(ap, gd_display_info_ref);

            return IOGraphicsDriver_GetDisplayInfo(drv, flavor, info);
        }

        case GDC_ENUM_DISPLAY_MODES: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int index = va_arg(ap, int);
            gd_display_mode_t* mode = va_arg(ap, gd_display_mode_t*);

            return IOGraphicsDriver_EnumDisplayModes(drv, index, mode);
        }


        //
        // Inherited Functions
        //
        default:
            return Handler_Super_Control(IOGraphicsHandler, cmd, ap, pOutResult);
    }
}


class_func_defs(IOGraphicsHandler, IODriverHandler,
override_func_def(control, IOGraphicsHandler, Handler)
);
