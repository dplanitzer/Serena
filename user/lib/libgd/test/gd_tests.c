// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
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
    gd_sprite_t spr = gdAcquireSprite(dev, -1);
    assert_not_null(spr);
    gd_cmdbuf_t cb = gdCreateCommandBuffer(dev, 64);
    assert_not_null(cb);
    struct gd_cmdbuf* cbp = cb;
    int n = 0;

    gdCmdBegin(cb);
    assert_false(cbp->overflowed);

    while (!cbp->overflowed && n < 100000) {
        errno = 0;
        gdCmdShowSprite(cb, spr, false);
        n++;
    }
    assert_true(cbp->overflowed);
    assert_int_eq(ENOSPC, errno);
    assert_true(cbp->next_addr <= cbp->end_addr);
    assert_true((size_t)(cbp->end_addr - cbp->next_addr) >= sizeof(gd_op_t));

    // Once overflowed, further commands are not recorded
    char* const next = cbp->next_addr;
    gdCmdShowSprite(cb, spr, false);
    assert_ptr_eq(next, cbp->next_addr);

    // The end command always fits
    gdCmdEnd(cb);
    assert_true(cbp->next_addr <= cbp->end_addr);
    assert_uint_eq(GD_OP_END, ((const gd_op_t*)(cbp->next_addr - sizeof(gd_op_t)))->opcode);

    errno = 0;
    assert_int_eq(-1, gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
    assert_int_eq(ENOSPC, errno);

    // gdCmdBegin() clears the overflow state
    gdCmdBegin(cb);
    assert_false(cbp->overflowed);
    gdCmdShowSprite(cb, spr, false);
    gdCmdEnd(cb);
    assert_false(cbp->overflowed);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));

    gdDestroyCommandBuffer(cb);
    gdReleaseSprite(spr);
    gdDestroyDevice(dev);
}


// Writes a command header at the byte offset 'offset' of the command buffer
static void put_op(gd_cmdbuf_t _Nonnull cb, size_t offset, int opcode, int size)
{
    gd_op_t* op = (gd_op_t*)(((struct gd_cmdbuf*)cb)->base_addr + offset);

    op->opcode = opcode;
    op->size = size;
}

static void assert_malformed(gd_cmdbuf_t _Nonnull cb, int queue_id)
{
    errno = 0;
    assert_int_eq(-1, gdSubmitCommandBuffer(cb, queue_id));
    assert_int_eq(EINVAL, errno);
}

// Queues must skip the commands that they don't know and must detect commands with
// an invalid size.
void gd_cmdbuf_format_test(int argc, char *argv[])
{
    static const int queues[2] = {GD_GRAPHICS_QUEUE, GD_VBL_QUEUE};
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdbuf_t cb = gdCreateCommandBuffer(dev, 64);
    assert_not_null(cb);
    struct gd_cmdbuf* cbp = cb;

    assert_ulong_eq(0, cbp->size & 3);

    for (int i = 0; i < 2; i++) {
        const int q = queues[i];

        // Unknown command, then end
        put_op(cb, 0, 0x7fff, 12);
        put_op(cb, 12, GD_OP_END, 4);
        assert_ok(gdSubmitCommandBuffer(cb, q));

        // The command after an unknown one is looked at
        put_op(cb, 12, 0x7fff, 0);
        assert_malformed(cb, q);

        // Nothing is looked at after the end command
        put_op(cb, 0, GD_OP_END, 4);
        put_op(cb, 4, 0x7fff, 0);
        assert_ok(gdSubmitCommandBuffer(cb, q));

        // Smaller than the header
        put_op(cb, 0, 0x7fff, 0);
        assert_malformed(cb, q);

        // Not a multiple of 4
        put_op(cb, 0, 0x7fff, 6);
        assert_malformed(cb, q);

        // Goes past the end of the buffer
        put_op(cb, 0, 0x7fff, cbp->size + 4);
        assert_malformed(cb, q);

        // Fills the whole buffer. The end command is missing
        put_op(cb, 0, 0x7fff, cbp->size);
        assert_ok(gdSubmitCommandBuffer(cb, q));
    }

    // Known command that is too small. Only the VBL queue knows it
    put_op(cb, 0, GD_OP_SPRITE_MOVE, 4);
    put_op(cb, 4, GD_OP_END, 4);
    assert_malformed(cb, GD_VBL_QUEUE);
    assert_ok(gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE));

    gdDestroyCommandBuffer(cb);
    gdDestroyDevice(dev);
}


#define WP_WIDTH        16
#define WP_HEIGHT       5
#define WP_SRC_STRIDE   6

// Checks gdWritePixels() by mapping the image and comparing the pixels.
void gd_write_pixels_test(int argc, char *argv[])
{
    static const struct {
        gd_pixfmt_t img_format;
        gd_pixfmt_t src_format;
        size_t      planes;
    } formats[] = {
        {GD_COLOR_INDEX1, GD_COLOR_INDEX1, 1},
        {GD_COLOR_INDEX3, GD_COLOR_INDEX3, 3},
        {GD_COLOR_INDEX8, GD_COLOR_INDEX8, 8},
        {GD_RGB_EHB_6, GD_RGB_EHB_6, 6},
        {GD_RGB_SPRITE_2, GD_COLOR_INDEX2, 2},
        {0, 0, 0}
    };
    static unsigned char src[8][WP_HEIGHT * WP_SRC_STRIDE];
    const void* planes[8];
    gd_image_data_t data;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);

    for (int p = 0; p < 8; p++) {
        for (int i = 0; i < WP_HEIGHT * WP_SRC_STRIDE; i++) {
            src[p][i] = (unsigned char)(p * 31 + i + 1);
        }
        planes[p] = src[p];
    }

    for (int i = 0; formats[i].planes > 0; i++) {
        gd_image_t img = gdCreateImage(dev, WP_WIDTH, WP_HEIGHT, formats[i].img_format);
        assert_not_null(img);

        assert_ok(gdWritePixels(img, planes, WP_SRC_STRIDE, formats[i].src_format));

        assert_ok(gdMapImage(img, GD_MAP_RDONLY, &data));
        assert_ulong_eq(formats[i].planes, data.planeCount);
        for (size_t p = 0; p < data.planeCount; p++) {
            for (int y = 0; y < WP_HEIGHT; y++) {
                const unsigned char* sp = &src[p][y * WP_SRC_STRIDE];
                const unsigned char* dp = (const unsigned char*)data.plane[p] + y * data.bytesPerRow;

                assert_uint_eq(sp[0], dp[0]);
                assert_uint_eq(sp[1], dp[1]);
            }
        }

        // The image is mapped
        errno = 0;
        assert_int_eq(-1, gdWritePixels(img, planes, WP_SRC_STRIDE, formats[i].src_format));
        assert_int_eq(EBUSY, errno);
        assert_ok(gdUnmapImage(img));

        // Wrong format
        errno = 0;
        assert_int_eq(-1, gdWritePixels(img, planes, WP_SRC_STRIDE, GD_COLOR_INDEX4));
        assert_int_eq(ENOTSUP, errno);

        gdDestroyImage(img);
    }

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
