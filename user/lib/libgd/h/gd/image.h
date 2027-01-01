// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _GD_IMAGE_H
#define _GD_IMAGE_H 1

#include <gd/types.h>

// Creates an image with a size of 'width' x 'height' pixels. Returns NULL with errno set on
// failure. The pixels are not initialized.
// Amiga: a GD_RGB_SPRITE_2 image is for a sprite and is initially transparent. Fails with
// EINVAL if it is wider than a sprite. See gdGetSpriteConstraints().
extern gd_image_t _Nullable gdCreateImage(gd_device_t _Nonnull device, int width, int height, gd_pixfmt_t format);

// Returns an image object that represents the front buffer of the display. The
// front buffer can be mapped by one process at a time (EBUSY otherwise). Use
// gdDestroyImage() to free the image object. This does not affect the front
// buffer itself. The image object remembers the size of the front buffer: create a new
// one after the display mode has changed.
extern gd_image_t _Nullable gdCreateFrontBufferImage(gd_device_t _Nonnull device);

// Destroys the image. Commands that were submitted before this call are still executed
// correctly. A sprite continues to show the image until another image is bound to it or
// the sprite is released.
extern void gdDestroyImage(gd_image_t _Nullable image);

// Returns 0 on success and -1 with errno set on failure.
extern int gdGetImageInfo(gd_image_t _Nonnull image, gd_image_info_t* _Nonnull pOutInfo);

// Maps the pixels of an image for direct access. An image can only be mapped once at
// a time (EBUSY otherwise). Use the 'bytesPerRow' of the mapping to get from one row of
// a plane to the next one. The rows are not necessarily contiguous in memory.
// Amiga: a GD_RGB_SPRITE_2 image is mapped as two planes.
// Returns 0 on success and -1 with errno set on failure.
extern int gdMapImage(gd_image_t _Nonnull image, int mode, gd_image_data_t* _Nonnull pOutMapping);

// Returns 0 on success and -1 with errno set on failure.
extern int gdUnmapImage(gd_image_t _Nonnull image);

// Replaces all pixels of the image with the pixels in 'planes'. 'planes' has one entry
// per plane, and 'bytesPerRow' is the distance from one row to the next one in all of
// them. 'format' is the format of 'planes' and must be the same as the format of the
// image (ENOTSUP otherwise). The pixels are copied by the CPU before this function
// returns. Fails with EBUSY if the image is mapped.
// Amiga: use GD_COLOR_INDEX2 for a GD_RGB_SPRITE_2 image. If its width is not a multiple
// of 8, then the unused bits in the last byte of a row should be 0 because they are visible.
// Returns 0 on success and -1 with errno set on failure.
extern int gdWritePixels(gd_image_t _Nonnull image, const void* _Nonnull planes[], size_t bytesPerRow, gd_pixfmt_t format);

#endif /* _GD_IMAGE_H */
