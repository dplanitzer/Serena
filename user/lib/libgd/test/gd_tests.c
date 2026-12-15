//
//  gd_tests.c
//  libgd tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <gd/gd.h>
#include <gd/display.h>
#include <stdlib.h>
#include "gd_priv.h"
#include "asserts.h"


// Fills a small command buffer until it overflows. Commands must never be
// written past the end of the buffer, room for the end command must remain and
// an overflowed buffer must not be submitted.
void gd_cmdbuf_overflow_test(int argc, char *argv[])
{
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_image_t img = gdCreateImage(dev, 16, 16, GD_COLOR_INDEX1);
    assert_not_null(img);
    gd_cmdbuf_t cb = gdCreateCommandBuffer(dev, 64);
    assert_not_null(cb);
    struct gd_cmdbuf* cbp = cb;
    int n = 0;

    gdCmdBegin(cb);
    assert_false(cbp->overflowed);

    while (!cbp->overflowed && n < 100000) {
        errno = 0;
        gdCmdClearPixels(cb, img);
        n++;
    }
    assert_true(cbp->overflowed);
    assert_int_eq(ENOSPC, errno);
    assert_true(cbp->next_addr <= cbp->end_addr);
    assert_true((size_t)(cbp->end_addr - cbp->next_addr) >= sizeof(gd_opcode_t));

    // Once overflowed, further commands are not recorded
    char* const next = cbp->next_addr;
    gdCmdClearPixels(cb, img);
    assert_ptr_eq(next, cbp->next_addr);

    // The end command always fits
    gdCmdEnd(cb);
    assert_true(cbp->next_addr <= cbp->end_addr);
    assert_uint_eq(GD_OPCODE_END, *(gd_opcode_t*)(cbp->next_addr - sizeof(gd_opcode_t)));

    errno = 0;
    assert_int_eq(-1, gdSubmitCommandBuffer(cb, GD_BLIT_QUEUE));
    assert_int_eq(ENOSPC, errno);

    // gdCmdBegin() clears the overflow state
    gdCmdBegin(cb);
    assert_false(cbp->overflowed);
    gdCmdClearPixels(cb, img);
    gdCmdEnd(cb);
    assert_false(cbp->overflowed);
    assert_ok(gdSubmitCommandBuffer(cb, GD_BLIT_QUEUE));

    gdDestroyCommandBuffer(cb);
    gdDestroyImage(img);
    gdDestroyDevice(dev);
}


// Checks that gdCmdWritePixels() records exactly one plane pointer per plane
// of the pixel format (GD_RGB_EHB_6 used to be counted as 1 plane). The
// commands are never submitted.
void gd_write_pixels_size_test(int argc, char *argv[])
{
    static const struct {
        gd_pixfmt_t format;
        size_t      planes;
    } formats[] = {
        {GD_COLOR_INDEX1, 1},
        {GD_COLOR_INDEX2, 2},
        {GD_COLOR_INDEX3, 3},
        {GD_COLOR_INDEX4, 4},
        {GD_COLOR_INDEX5, 5},
        {GD_COLOR_INDEX6, 6},
        {GD_COLOR_INDEX7, 7},
        {GD_COLOR_INDEX8, 8},
        {GD_RGB_HAM_6, 6},
        {GD_RGB_EHB_6, 6},
        {GD_RGB_SPRITE_2, 1},
        {0, 0}
    };
    static char dummy[8];
    const void* planes[8];
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_image_t img = gdCreateImage(dev, 16, 16, GD_COLOR_INDEX1);
    assert_not_null(img);
    gd_cmdbuf_t cb = gdCreateCommandBuffer(dev, 1024);
    assert_not_null(cb);
    struct gd_cmdbuf* cbp = cb;

    for (int i = 0; i < 8; i++) {
        planes[i] = &dummy[i];
    }

    for (int i = 0; formats[i].planes > 0; i++) {
        gdCmdBegin(cb);
        gdCmdWritePixels(cb, img, planes, 2, formats[i].format);
        assert_false(cbp->overflowed);

        const struct gd_op_write_pixels* op = (const struct gd_op_write_pixels*)cbp->base_addr;
        assert_ulong_eq(sizeof(struct gd_op_write_pixels) + (formats[i].planes - 1) * sizeof(void*), cbp->next_addr - cbp->base_addr);
        assert_ptr_eq(planes[formats[i].planes - 1], op->plane[formats[i].planes - 1]);
    }

    gdDestroyCommandBuffer(cb);
    gdDestroyImage(img);
    gdDestroyDevice(dev);
}


// Sprites must really be released (gdReleaseSprite() used to destroy the image
// with the sprite's id instead) and gdAcquireSprites() must clear the output
// array on failure.
void gd_sprite_test(int argc, char *argv[])
{
    gd_sprite_t sprites[9];
    gd_image_info_t info;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_image_t img = gdCreateImage(dev, 16, 16, GD_RGB_SPRITE_2);
    assert_not_null(img);

    // Too many sprites -> EINVAL and all entries NULL
    for (int i = 0; i < 9; i++) {
        sprites[i] = &sprites[i];
    }
    errno = 0;
    assert_int_eq(-1, gdAcquireSprites(dev, -1, 9, sprites));
    assert_int_eq(EINVAL, errno);
    for (int i = 0; i < 9; i++) {
        assert_null(sprites[i]);
    }

    // Acquiring more often than there are hardware sprites only works if the
    // sprites are released again
    for (int i = 0; i < 20; i++) {
        assert_ok(gdAcquireSprites(dev, -1, 2, sprites));
        assert_not_null(sprites[0]);
        assert_not_null(sprites[1]);
        gdReleaseSprites(sprites, 2);
    }

    for (int i = 0; i < 20; i++) {
        gd_sprite_t spr = gdAcquireSprite(dev, -1);

        assert_not_null(spr);
        gdReleaseSprite(spr);
    }

    // The image must have survived all the sprite releases
    assert_ok(gdGetImageInfo(img, &info));

    gdDestroyImage(img);
    gdDestroyDevice(dev);
}


// Enumerates all display modes. The end of the list must be reported with
// errno == 0.
void gd_enum_modes_test(int argc, char *argv[])
{
    gd_display_mode_t mode;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    int i = 0;

    while (gdEnumDisplayModes(dev, i, &mode) && i < 1000) {
        i++;
    }
    assert_int_eq(0, errno);
    assert_int_ge(1, i);

    gdDestroyDevice(dev);
}
