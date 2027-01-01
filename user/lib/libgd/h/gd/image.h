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

// Return the image objects of the front and back buffer of the display. They belong to the
// device and always have the same address. So you need to call this only once, and again after
// another process has changed the display mode, because the image objects remember the size of
// the buffers. gdDisplayMode() updates them on its own.
// The front buffer is what is on the screen. The back buffer only exists if the display mode
// was set with GD_CAP_DOUBLE_BUFFERED. gdGetBackBufferImage() returns NULL otherwise.
// The names stay the same when the buffers are swapped: a drawing command always draws to the
// image that has the name at the time when the command buffer is submitted.
//
// Every buffer can be mapped by one process at a time (EBUSY otherwise). A mapping belongs to
// the memory and not to the name: a back buffer that is mapped while it is swapped is unmapped
// with the image object of the front buffer. It is fine to map both buffers once and to trade
// the addresses after every swap.
extern gd_image_t _Nonnull gdGetFrontBufferImage(gd_device_t _Nonnull device);
extern gd_image_t _Nullable gdGetBackBufferImage(gd_device_t _Nonnull device);

// Destroys the image. Commands that were submitted before this call are still executed
// correctly. A sprite continues to show the image until another image is bound to it or
// the sprite is released.
// Returns 0 on success and -1 with errno set on failure: EBUSY if the image is mapped, and
// EINVAL for the front and back buffer. The image continues to exist in this case.
extern int gdDestroyImage(gd_image_t _Nullable image);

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
