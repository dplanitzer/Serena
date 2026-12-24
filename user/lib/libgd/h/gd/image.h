// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_IMAGE_H
#define _GD_IMAGE_H 1

#include <gd/types.h>

extern gd_image_t _Nullable gdCreateImage(gd_device_t _Nonnull device, int width, int height, gd_pixfmt_t format);

// Returns an image object that represents the front buffer of the display. The
// front buffer can be mapped by one process at a time (EBUSY otherwise). Use
// gdDestroyImage() to free the image object. This does not affect the front
// buffer itself.
extern gd_image_t _Nullable gdCreateFrontBufferImage(gd_device_t _Nonnull device);

extern void gdDestroyImage(gd_image_t _Nullable image);

// Returns 0 on success and -1 with errno set on failure.
extern int gdGetImageInfo(gd_image_t _Nonnull image, gd_image_info_t* _Nonnull pOutInfo);
// Returns 0 on success and -1 with errno set on failure.
extern int gdMapImage(gd_image_t _Nonnull image, int mode, gd_image_data_t* _Nonnull pOutMapping);
// Returns 0 on success and -1 with errno set on failure.
extern int gdUnmapImage(gd_image_t _Nonnull image);

#endif /* _GD_IMAGE_H */
