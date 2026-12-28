// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gd_priv.h"
#include <gd/image.h>
#include <stdlib.h>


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

    return ip;
}

gd_image_t _Nullable gdCreateFrontBufferImage(gd_device_t _Nonnull device)
{
    struct gd_device* dp = device;
    struct gd_image* ip = calloc(1, sizeof(struct gd_image));

    if (ip) {
        ip->dev_d = dp->fd;
        ip->img_d = GD_FRONT_BUFFER;
    }

    return ip;
}

void gdDestroyImage(gd_image_t _Nullable image)
{
    struct gd_image* ip = image;

    if (ip) {
        if (ip->img_d != GD_FRONT_BUFFER) {
            fd_cntl(ip->dev_d, GDC_DESTROY_IMAGE, ip->img_d);
        }
        free(ip);
    }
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
