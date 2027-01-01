// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include "video_conf.h"
#include <ext/math.h>
#include <limits.h>
#include <string.h>
#include <kern/kalloc.h>
#include <kpi/process.h>

// Maximum image size in pixels. Keeps all image byte size calculations far away
// from size_t overflow (8 planes * 8192 * 8192 / 8 = 64MB)
#define GD_MAX_IMAGE_WIDTH  8192
#define GD_MAX_IMAGE_HEIGHT 8192


// The slots before this one belong to the pre-defined image names
#define FIRST_DYNAMIC_SLOT  5

// Images by slot number. The id of an image contains its slot. See _gdcGetImageSlot().
// Slot 0 is never used
static image_t* _Nullable   g_image_table[IMAGE_TABLE_SIZE];
static int                  g_image_generation;


static bool _is_valid_pixel_format(gd_pixfmt_t format)
{
    switch (format) {
        case GD_COLOR_INDEX1:
        case GD_COLOR_INDEX2:
        case GD_COLOR_INDEX3:
        case GD_COLOR_INDEX4:
        case GD_COLOR_INDEX5:
        case GD_COLOR_INDEX6:
        case GD_COLOR_INDEX7:
        case GD_COLOR_INDEX8:
        case GD_RGB_HAM_6:
        case GD_RGB_HAM_8:
        case GD_RGB_EHB_6:
        case GD_RGB_SPRITE_2:
            return true;

        default:
            return false;
    }
}

static errno_t _alloc_mem(image_t* _Nonnull self, size_t nbytes)
{
    const errno_t err = kalloc_options(nbytes + 2*IMAGE_GUARD_SIZE + PLANE_ALIGNMENT, KALLOC_OPTION_UNIFIED, (void**) &self->mem);

    if (err == EOK) {
        self->plane[0] = __Ceil_Ptr_PowerOf2(self->mem + IMAGE_GUARD_SIZE, PLANE_ALIGNMENT);
    }
    return err;
}

static errno_t _alloc_single_plane(image_t* _Nonnull self)
{
    decl_try_err();
    size_t nbytes;

    switch (self->pixelFormat) {
        case GD_RGB_SPRITE_2:
            // Control words, pixels and end marker. See _gdcGetMaxSpriteWidth()
            nbytes = 2 * self->bytesPerRow * (self->height + 2);
            break;

        default:
            nbytes = self->bytesPerRow * self->height;
            break;
    }

    try(_alloc_mem(self, nbytes));

    if (self->pixelFormat == GD_RGB_SPRITE_2) {
        // The application only writes the pixels that are part of the image
        memset(self->plane[0], 0, nbytes);
    }

catch:
    return err;
}

static errno_t _alloc_multi_plane(image_t* _Nonnull self)
{
    decl_try_err();
    const size_t bytesPerPlane = self->bytesPerRow * self->height;
    const size_t bytesPerClusteredPlane = __Ceil_PowerOf2(bytesPerPlane, PLANE_ALIGNMENT);
    const size_t clusteredSize = self->planeCount * bytesPerClusteredPlane;

    // Allocate the planes. Note that we try to cluster the planes whenever possible.
    // This means that we allocate a single contiguous memory range big enough to
    // hold all planes. We only allocate independent planes if we're not able to
    // allocate a big enough contiguous memory region because DMA memory has become
    // too fragmented to pull this off. Individual planes in a clustered planes
    // configuration are aligned to PLANE_ALIGNMENT.

    err = _alloc_mem(self, clusteredSize);
    if (err == EOK) {
        for (int8_t i = 1; i < self->planeCount; i++) {
            self->plane[i] = self->plane[i - 1] + bytesPerClusteredPlane;
        }
    }

    return err;
}

static void _destroy(image_t* _Nonnull self)
{
    _gdcConcealImage(self);
    kfree(self->mem);
    kfree(self);
}


errno_t _gdcCreateImage(pid_t pid, int width, int height, gd_pixfmt_t pixelFormat, image_t* _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    image_t* self = NULL;

    if (width <= 0 || width > GD_MAX_IMAGE_WIDTH || height <= 0 || height > GD_MAX_IMAGE_HEIGHT) {
        return EINVAL;
    }
    if (!_is_valid_pixel_format(pixelFormat)) {
        return EINVAL;
    }
    if (pixelFormat == GD_RGB_SPRITE_2 && width > _gdcGetMaxSpriteWidth()) {
        return EINVAL;
    }


    try(kalloc_cleared(sizeof(image_t), (void**) &self));
    
    self->ownerPid = pid;
    self->refCount = 1;
    self->pixelFormat = pixelFormat;
    self->width = width;
    self->height = height;
    if (pixelFormat == GD_RGB_SPRITE_2) {
        self->bytesPerRow = _gdcGetMaxSpriteWidth() >> 3;
    }
    else {
        self->bytesPerRow = ((width + 15) >> 4) << 1;   // Must be a multiple of at least words (16bits)
    }
    self->planeCount = _gdGetPlaneCount(pixelFormat);


    if (self->planeCount == 1) {
        try(_alloc_single_plane(self));
    }
    else {
        try(_alloc_multi_plane(self));
    }
    

    *pOutSelf = self;
    return EOK;
    
catch:
    if (self) {
        _destroy(self);
    }
    return err;
}

// Makes the image publicly accessible by 'id'. The slot that belongs to the id must
// be free.
void _gdcPublishImage(image_t* _Nonnull self, int id)
{
    g_image_table[_gdcGetImageSlot(id)] = self;
    self->id = id;
}

// Makes the image no longer publicly accessible by its id
void _gdcConcealImage(image_t* _Nonnull self)
{
    if (self->id != 0) {
        g_image_table[_gdcGetImageSlot(self->id)] = NULL;
        self->id = 0;
    }
}

// Returns a new id for an image that is allocated at runtime. 0 is returned if all
// slots are in use. An id is the number of a free slot plus a generation number. So
// the id of a destroyed image is not mistaken for the id of a newer image in the same
// slot.
static int _new_image_id(void)
{
    for (int i = FIRST_DYNAMIC_SLOT; i < IMAGE_TABLE_SIZE; i++) {
        if (g_image_table[i] == NULL) {
            g_image_generation++;
            if (g_image_generation > INT_MAX / IMAGE_TABLE_SIZE) {
                g_image_generation = 1;
            }

            return g_image_generation * IMAGE_TABLE_SIZE + i;
        }
    }

    return 0;
}

errno_t gdcCreateImage(pid_t pid, int width, int height, gd_pixfmt_t pixelFormat, int* _Nonnull pOutId)
{
    decl_try_err();
    image_t* self;

    err = _gdcCreateImage(pid, width, height, pixelFormat, &self);
    if (err == ENOMEM) {
        // The application may have destroyed an image that is still waiting to be freed
        err = _gdcWaitForPendingImages();
        if (err == EOK) {
            err = _gdcCreateImage(pid, width, height, pixelFormat, &self);
        }
    }
    if (err != EOK) {
        return err;
    }


    const int id = _new_image_id();
    if (id == 0) {
        _gdcReleaseImage(self);
        return EMFILE;
    }

    _gdcPublishImage(self, id);
    *pOutId = id;
    return EOK;
}

image_t* _Nullable _gdcGetImageById(pid_t pid, int id)
{
    image_t* self = g_image_table[_gdcGetImageSlot(id)];

    // Image owned by process or the kernel is fine. Kernel owned images are
    // things like framebuffer, mouse cursor, etc
    if (self && self->id == id && (self->ownerPid == pid || self->ownerPid == PID_KERNELD)) {
        return self;
    }
    return NULL;
}

void _gdcReleaseImage(image_t* _Nullable self)
{
    if (self) {
        self->refCount--;
        if (self->refCount == 0) {
            _destroy(self);
        }
    }
}

// The image stays alive as long as a sprite shows it or a submitted command refers to it
static void _destroy_image(image_t* _Nonnull self)
{
    _gdcConcealImage(self);
    _gdcReleaseImage(self);
}

errno_t gdcDestroyImage(pid_t pid, int id)
{
    switch (id) {
        case 0:
            return EOK;

        case GD_FRONT_BUFFER:
        case GD_BACK_BUFFER:
            return EINVAL;

        default:
            break;
    }


    image_t* self = _gdcGetImageById(pid, id);
    if (self) {
        if (_gdcIsImageMapped(self)) {
            return EBUSY;
        }

        _destroy_image(self);
        return EOK;
    } else {
        return EINVAL;
    }
}

void gdcDestroyImagesOwnedBy(pid_t pid)
{
    for (int i = 0; i < IMAGE_TABLE_SIZE; i++) {
        image_t* it = g_image_table[i];

        if (it && it->ownerPid == pid) {
            _destroy_image(it);
        }
    }
}

errno_t gdcGetImageInfo(pid_t pid, int id, gd_image_info_t* _Nonnull pOutInfo)
{
    image_t* self = _gdcGetImageById(pid, id);

    if (self == NULL) {
        return EINVAL;
    }

    pOutInfo->width = _gdcGetImageWidth(self);
    pOutInfo->height = _gdcGetImageHeight(self);
    pOutInfo->pixelFormat = _gdcGetImagePixelFormat(self);

    return EOK;
}

void _gdcGetImageData(const image_t* _Nonnull self, gd_image_data_t* _Nonnull pOutData)
{
    if (_gdcGetImagePixelFormat(self) == GD_RGB_SPRITE_2) {
        // The rows of the two planes alternate. They start after the control words
        pOutData->planeCount = 2;
        pOutData->bytesPerRow = 2 * _gdcGetImageBytesPerRow(self);
        pOutData->plane[0] = _gdcGetImagePlane(self, 0) + 2 * _gdcGetImageBytesPerRow(self);
        pOutData->plane[1] = _gdcGetImagePlane(self, 0) + 3 * _gdcGetImageBytesPerRow(self);
        return;
    }

    pOutData->planeCount = _gdcGetImagePlaneCount(self);
    pOutData->bytesPerRow = _gdcGetImageBytesPerRow(self);
    for (size_t i = 0; i < pOutData->planeCount; i++) {
        pOutData->plane[i] = _gdcGetImagePlane(self, i);
    }
}

errno_t gdcMapImage(pid_t pid, int id, int mode, gd_image_data_t* _Nonnull pOutMapping)
{
    image_t* self = _gdcGetImageById(pid, id);

    if (self == NULL || (mode != GD_MAP_RDONLY && mode != GD_MAP_RW)) {
        return EINVAL;
    }
    if (_gdcIsImageMapped(self)) {
        return EBUSY;
    }

    _gdcGetImageData(self, pOutMapping);

    self->flags |= GD_IMAGE_MAPPED;
    self->mapperPid = pid;

    return EOK;
}

errno_t gdcUnmapImage(pid_t pid, int id)
{
    image_t* self = _gdcGetImageById(pid, id);

    if (self == NULL) {
        return EINVAL;
    }


    if (_gdcIsImageMapped(self) && self->mapperPid == pid) {
        self->flags &= ~GD_IMAGE_MAPPED;
        return EOK;
    }
    else {
        // Not mapped or mapped by someone else
        return EINVAL;
    }
}

void gdcUnmapImagesMappedBy(pid_t pid)
{
    for (int i = 0; i < IMAGE_TABLE_SIZE; i++) {
        image_t* it = g_image_table[i];

        if (it && _gdcIsImageMapped(it) && it->mapperPid == pid) {
            it->flags &= ~GD_IMAGE_MAPPED;
        }
    }
}

// Not for sprite images. They are blank when they are created.
void _gdcClearPixels(image_t* _Nonnull self)
{
    for (int8_t p = 0; p < self->planeCount; p++) {
        memset(self->plane[p], 0, self->bytesPerRow * self->height);
    }
}
