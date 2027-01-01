// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/image.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>


// Remembers the geometry of the image. So the drawing commands don't have to ask the
// driver for it.
static void _gdInitGeometry(struct gd_image* _Nonnull ip, int width, int height, gd_pixfmt_t format)
{
    ip->width = width;
    ip->height = height;
    // Amiga: a row is a multiple of 16 pixels
    ip->bytesPerRow = ((width + 15) >> 4) << 1;

    switch (format) {
        case GD_RGB_HAM_6:
        case GD_RGB_EHB_6:
            ip->planeCount = 6;
            break;

        case GD_RGB_HAM_8:
            ip->planeCount = 8;
            break;

        case GD_RGB_SPRITE_2:
            // Amiga: the planes are interleaved
            ip->planeCount = 0;
            break;

        default:
            // GD_COLOR_INDEXn has n planes
            ip->planeCount = format - GD_COLOR_INDEX1 + 1;
            break;
    }
    ip->planeMask = (1 << ip->planeCount) - 1;
}

gd_image_t _Nullable gdCreateImage(gd_device_t _Nonnull device, int width, int height, gd_pixfmt_t format)
{
    struct gd_device* dp = device;
    struct gd_image* ip = calloc(1, sizeof(struct gd_image));

    if (ip == NULL) {
        return NULL;
    }

    ip->dev_d = dp->fd;
    ip->img_d = fd_cntl(dp->fd, GDC_CREATE_IMAGE, width, height, format);
    if (ip->img_d < 0) {
        free(ip);
        return NULL;
    }
    _gdInitGeometry(ip, width, height, format);

    return ip;
}

static void _gdUpdateFramebuffer(struct gd_device* _Nonnull dp, struct gd_image* _Nonnull ip, int id)
{
    gd_image_info_t info;

    ip->dev_d = dp->fd;
    ip->img_d = id;
    if (gdGetImageInfo(ip, &info) == 0) {
        _gdInitGeometry(ip, info.width, info.height, info.pixelFormat);
    }
    else {
        ip->img_d = 0;
    }
}

void _gdUpdateFramebuffers(struct gd_device* _Nonnull dp)
{
    const int old_errno = errno;

    _gdUpdateFramebuffer(dp, &dp->front_buffer, GD_FRONT_BUFFER);
    _gdUpdateFramebuffer(dp, &dp->back_buffer, GD_BACK_BUFFER);
    errno = old_errno;      // it's not an error if there is no back buffer
}

gd_image_t _Nonnull gdGetFrontBufferImage(gd_device_t _Nonnull device)
{
    struct gd_device* dp = device;

    _gdUpdateFramebuffers(dp);
    return &dp->front_buffer;
}

gd_image_t _Nullable gdGetBackBufferImage(gd_device_t _Nonnull device)
{
    struct gd_device* dp = device;

    _gdUpdateFramebuffers(dp);
    return (dp->back_buffer.img_d != 0) ? &dp->back_buffer : NULL;
}

int gdDestroyImage(gd_image_t _Nullable image)
{
    struct gd_image* ip = image;

    if (ip) {
        // The driver rejects the front and back buffer. 0 is a back buffer that doesn't exist
        // anymore
        if (ip->img_d == 0) {
            errno = EINVAL;
            return -1;
        }
        if (fd_cntl(ip->dev_d, GDC_DESTROY_IMAGE, ip->img_d) != 0) {
            return -1;
        }
        free(ip);
    }
    return 0;
}

int gdGetImageInfo(gd_image_t _Nonnull image, gd_image_info_t* _Nonnull pOutInfo)
{
    struct gd_image* ip = image;

    return fd_cntl(ip->dev_d, GDC_GET_IMAGE_INFO, ip->img_d, pOutInfo);
}

int gdMapImage(gd_image_t _Nonnull image, int mode, gd_image_data_t* _Nonnull pOutMapping)
{
    struct gd_image* ip = image;

    return fd_cntl(ip->dev_d, GDC_MAP_IMAGE, ip->img_d, mode, pOutMapping);
}

int gdUnmapImage(gd_image_t _Nonnull image)
{
    struct gd_image* ip = image;

    return fd_cntl(ip->dev_d, GDC_UNMAP_IMAGE, ip->img_d);
}

int gdWritePixels(gd_image_t _Nonnull image, const void* _Nonnull planes[], size_t bytesPerRow, gd_pixfmt_t format)
{
    gd_image_info_t info;
    gd_image_data_t data;

    if (gdGetImageInfo(image, &info) != 0) {
        return -1;
    }

    // Amiga: the pixels of a sprite image are the same as those of a 2 plane image
    if (format != ((info.pixelFormat == GD_RGB_SPRITE_2) ? GD_COLOR_INDEX2 : info.pixelFormat)) {
        errno = ENOTSUP;
        return -1;
    }

    if (gdMapImage(image, GD_MAP_RW, &data) != 0) {
        return -1;
    }

    const size_t nbytes = (info.width + 7) >> 3;

    for (size_t p = 0; p < data.planeCount; p++) {
        const char* sp = planes[p];
        char* dp = data.plane[p];

        for (int y = 0; y < info.height; y++) {
            memcpy(dp, sp, nbytes);
            sp += bytesPerRow;
            dp += data.bytesPerRow;
        }
    }

    return gdUnmapImage(image);
}
