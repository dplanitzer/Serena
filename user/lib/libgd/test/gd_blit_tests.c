// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <gd/gd.h>
#include <gd/display.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include "gd_priv.h"
#include "asserts.h"


#define BT_MAX_WIDTH    80
#define BT_MAX_HEIGHT   7
#define BT_PLANES       2
#define BT_PLANE_SIZE   (((BT_MAX_WIDTH + 15) / 16) * 2 * BT_MAX_HEIGHT)

// An image that stays mapped all the time and a copy of its pixels in regular memory. The
// CPU executes all commands on the copy.
typedef struct bt_image {
    gd_image_t      img;
    gd_image_data_t data;
    int             width;
    int             height;
    unsigned char   shadow[BT_PLANES][BT_PLANE_SIZE];
} bt_image_t;


static int rnd(int lo, int hi)
{
    return lo + rand() % (hi - lo + 1);
}

static int get_pixel(const unsigned char* _Nonnull p, size_t bytesPerRow, int x, int y)
{
    return (p[y * (int)bytesPerRow + (x >> 3)] >> (7 - (x & 7))) & 1;
}

static void set_pixel(unsigned char* _Nonnull p, size_t bytesPerRow, int x, int y, int bit)
{
    unsigned char* bp = &p[y * (int)bytesPerRow + (x >> 3)];
    const unsigned char mask = 0x80 >> (x & 7);

    if (bit) {
        *bp |= mask;
    }
    else {
        *bp &= ~mask;
    }
}

static void bt_randomize(bt_image_t* _Nonnull self)
{
    const size_t size = self->data.bytesPerRow * self->height;

    for (int p = 0; p < BT_PLANES; p++) {
        for (size_t i = 0; i < size; i++) {
            self->shadow[p][i] = (unsigned char)(rand() >> 4);
        }
        memcpy(self->data.plane[p], self->shadow[p], size);
    }
}

static void bt_create(bt_image_t* _Nonnull self, gd_device_t _Nonnull dev, int width, int height)
{
    self->width = width;
    self->height = height;
    self->img = gdCreateImage(dev, width, height, GD_COLOR_INDEX2);
    assert_not_null(self->img);
    assert_ok(gdMapImage(self->img, GD_MAP_RW, &self->data));
    assert_size_eq(((struct gd_image*)self->img)->bytesPerRow, self->data.bytesPerRow);
    assert_size_eq(((struct gd_image*)self->img)->planeCount, self->data.planeCount);
    bt_randomize(self);
}

static void bt_destroy(bt_image_t* _Nonnull self)
{
    assert_ok(gdUnmapImage(self->img));
    gdDestroyImage(self->img);
}

static bool bt_is_equal(const bt_image_t* _Nonnull self)
{
    for (int p = 0; p < BT_PLANES; p++) {
        if (memcmp(self->data.plane[p], self->shadow[p], self->data.bytesPerRow * self->height)) {
            return false;
        }
    }
    return true;
}

static bool is_inside(const bt_image_t* _Nonnull self, int x, int y)
{
    return x >= 0 && x < self->width && y >= 0 && y < self->height;
}

static void cpu_fill(bt_image_t* _Nonnull dst, int x, int y, int width, int height, int color)
{
    for (int p = 0; p < BT_PLANES; p++) {
        for (int yi = y; yi < y + height; yi++) {
            for (int xi = x; xi < x + width; xi++) {
                if (is_inside(dst, xi, yi)) {
                    set_pixel(dst->shadow[p], dst->data.bytesPerRow, xi, yi, (color >> p) & 1);
                }
            }
        }
    }
}

static void cpu_copy(bt_image_t* _Nonnull dst, int dx, int dy, const bt_image_t* _Nonnull src, int sx, int sy, int width, int height, int minterm)
{
    static unsigned char s_bits[BT_PLANE_SIZE];

    for (int p = 0; p < BT_PLANES; p++) {
        // The source and the destination may be the same image
        memcpy(s_bits, src->shadow[p], BT_PLANE_SIZE);

        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                if (is_inside(dst, dx + x, dy + y) && is_inside(src, sx + x, sy + y)) {
                    const int s = get_pixel(s_bits, src->data.bytesPerRow, sx + x, sy + y);
                    const int d = get_pixel(dst->shadow[p], dst->data.bytesPerRow, dx + x, dy + y);

                    set_pixel(dst->shadow[p], dst->data.bytesPerRow, dx + x, dy + y, (minterm >> (4 + s * 2 + d)) & 1);
                }
            }
        }
    }
}

static gd_cmdbuf_t _Nonnull begin(gd_cmdpool_t _Nonnull pool)
{
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);

    assert_not_null(cb);
    gdCmdBegin(cb);
    return cb;
}

static void submit(gd_cmdbuf_t _Nonnull cb)
{
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE));
}

static void check_fill(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, bt_image_t* _Nonnull dst, int x, int y, int width, int height, int color)
{
    gd_cmdbuf_t cb = begin(pool);

    gdCmdFillRect(cb, dst->img, x, y, width, height, color);
    submit(cb);
    cpu_fill(dst, x, y, width, height, color);

    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    if (!bt_is_equal(dst)) {
        printf("fill: image %dx%d, rect %d,%d %dx%d, color %d\n", dst->width, dst->height, x, y, width, height, color);
        assert_true(false);
    }
}

static void check_copy(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, bt_image_t* _Nonnull dst, int dx, int dy, bt_image_t* _Nonnull src, int sx, int sy, int width, int height, int minterm)
{
    gd_cmdbuf_t cb = begin(pool);

    gdCmdCopyRect(cb, dst->img, dx, dy, src->img, sx, sy, width, height, minterm);
    submit(cb);
    cpu_copy(dst, dx, dy, src, sx, sy, width, height, minterm);

    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    if (!bt_is_equal(dst) || !bt_is_equal(src)) {
        printf("copy: dst %dx%d, src %dx%d%s, %d,%d -> %d,%d %dx%d, minterm $%x\n", dst->width, dst->height, src->width, src->height, (dst == src) ? " (same)" : "", sx, sy, dx, dy, width, height, minterm);
        assert_true(false);
    }
}

// Compares fills and copies with the same operation done by the CPU.
void gd_blit_test(int argc, char *argv[])
{
    static const int minterms[] = {
        GD_MINTERM_COPY, GD_MINTERM_COPY_NOT, GD_MINTERM_AND, GD_MINTERM_AND_NOT, GD_MINTERM_OR, GD_MINTERM_XOR
    };
    static bt_image_t a, b;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 512, 0);
    assert_not_null(pool);


    // All combinations of source and destination alignment
    bt_create(&a, dev, BT_MAX_WIDTH, 3);
    bt_create(&b, dev, BT_MAX_WIDTH, 3);
    for (int i = 0; i < 256; i++) {
        const int dx = i & 15, sx = i >> 4;

        check_copy(dev, pool, &a, dx, 0, &b, sx, 0, rnd(1, 64), 3, GD_MINTERM_COPY);
        check_copy(dev, pool, &a, 48 + dx, 0, &b, 48 + sx, 0, rnd(1, 40), 3, GD_MINTERM_XOR);
    }
    bt_destroy(&b);
    bt_destroy(&a);


    // Random sizes and positions. Includes rectangles that are partially or completely
    // outside of the image
    for (int i = 0; i < 40; i++) {
        bt_create(&a, dev, rnd(1, BT_MAX_WIDTH), rnd(1, BT_MAX_HEIGHT));
        bt_create(&b, dev, rnd(1, BT_MAX_WIDTH), rnd(1, BT_MAX_HEIGHT));

        for (int j = 0; j < 20; j++) {
            const int w = rnd(0, BT_MAX_WIDTH + 4), h = rnd(0, BT_MAX_HEIGHT + 1);
            const int dx = rnd(-6, a.width), dy = rnd(-2, a.height);
            const int mt = minterms[rnd(0, 5)];

            if ((j % 10) == 0) {
                bt_randomize(&a);
            }

            switch (j & 3) {
                case 0:
                    check_fill(dev, pool, &a, dx, dy, w, h, rnd(0, 3));
                    break;

                case 1:
                    check_copy(dev, pool, &a, dx, dy, &b, rnd(-6, b.width), rnd(-2, b.height), w, h, mt);
                    break;

                case 2:
                    // Overlapping
                    check_copy(dev, pool, &a, dx, dy, &a, dx + rnd(-20, 20), dy + rnd(-2, 2), w, h, mt);
                    break;

                default:
                    // Overlapping, same rows
                    check_copy(dev, pool, &a, dx, dy, &a, dx + rnd(-20, 20), dy, w, h, mt);
                    break;
            }
        }

        bt_destroy(&b);
        bt_destroy(&a);
    }


    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


#define BIG_WIDTH   1100
#define BIG_HEIGHT  1040

// Overlapping copies and fills of a big image. Only looks at some of the pixels.
static void test_big_blits(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool)
{
    static const struct {
        int dx, dy;
    } dirs[] = {
        {5, 0}, {-5, 0}, {0, 3}, {0, -3}, {5, 3}, {-5, 3}, {5, -3}, {-5, -3}
    };
    gd_image_data_t data;
    gd_image_t img = gdCreateImage(dev, BIG_WIDTH, BIG_HEIGHT, GD_COLOR_INDEX1);
    assert_not_null(img);
    assert_ok(gdMapImage(img, GD_MAP_RW, &data));
    unsigned char* pixels = data.plane[0];
    const size_t bpr = data.bytesPerRow;
    const size_t size = bpr * BIG_HEIGHT;
    unsigned char* old = malloc(size);
    assert_not_null(old);

    for (size_t i = 0; i < size; i++) {
        pixels[i] = (unsigned char)(rand() >> 4);
    }

    for (int i = 0; i < 8; i++) {
        const int dx = dirs[i].dx, dy = dirs[i].dy;
        gd_cmdbuf_t cb = begin(pool);

        memcpy(old, pixels, size);
        gdCmdCopyRect(cb, img, dx, dy, img, 0, 0, BIG_WIDTH, BIG_HEIGHT, GD_MINTERM_COPY);
        submit(cb);
        assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));

        for (int j = 0; j < 10000; j++) {
            const int x = rnd(0, BIG_WIDTH - 1);
            const int y = (j & 1) ? rnd(0, BIG_HEIGHT - 1) : rnd(1015, 1035);
            const bool is_changed = (x - dx >= 0 && x - dx < BIG_WIDTH && y - dy >= 0 && y - dy < BIG_HEIGHT);
            const int expected = (is_changed) ? get_pixel(old, bpr, x - dx, y - dy) : get_pixel(old, bpr, x, y);

            if (get_pixel(pixels, bpr, x, y) != expected) {
                printf("big copy: %d,%d, pixel %d,%d\n", dx, dy, x, y);
                assert_true(false);
            }
        }
    }


    gd_cmdbuf_t cb = begin(pool);
    gdCmdFillRect(cb, img, 0, 0, BIG_WIDTH, BIG_HEIGHT, 1);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    for (int j = 0; j < 20000; j++) {
        assert_int_eq(1, get_pixel(pixels, bpr, rnd(0, BIG_WIDTH - 1), rnd(0, BIG_HEIGHT - 1)));
    }

    cb = begin(pool);
    gdCmdClearPixels(cb, img);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    for (size_t i = 0; i < size; i++) {
        if (pixels[i] != 0) {
            assert_true(false);
        }
    }


    free(old);
    assert_ok(gdUnmapImage(img));
    gdDestroyImage(img);
}

// ECS and AGA are able to do a blit of this size at once. The second pass splits it up like
// on OCS.
void gd_blit_big_test(int argc, char *argv[])
{
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 1024, 0);
    assert_not_null(pool);
    struct gd_cmdpool* pp = pool;

    test_big_blits(dev, pool);
    if (pp->max_tile_words > 63) {
        pp->max_tile_words = 63;
        pp->max_tile_height = 1024;
        test_big_blits(dev, pool);
    }

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


// A fill of the whole 32 x 4 pixels image
static void init_raw_blit(gd_op_blit_t* _Nonnull op, gd_image_t _Nonnull img)
{
    memset(op, 0, sizeof(gd_op_blit_t));
    op->op.opcode = GD_OP_BLIT;
    op->op.size = sizeof(gd_op_blit_t);
    op->dstImageId = ((struct gd_image*)img)->img_d;
    op->bltcon0 = 0x0100;
    op->bltafwm = 0xffff;
    op->bltalwm = 0xffff;
    op->height = 4;
    op->width = 2;
    op->planeMask = 0xff;
    op->color = 0xff;
    op->minterm[0] = 0x00;
    op->minterm[1] = 0xff;
}

// Executes the command and returns true if it has changed the image
static bool run_raw_blit(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, const gd_op_blit_t* _Nonnull op, const gd_image_data_t* _Nonnull data)
{
    uint32_t* pixels = data->plane[0];
    gd_cmdbuf_t cb = begin(pool);
    struct gd_cmdbuf* cbp = cb;

    for (int i = 0; i < 4; i++) {
        pixels[i] = 0;
    }
    memcpy(cbp->next_addr, op, sizeof(gd_op_blit_t));
    cbp->next_addr += sizeof(gd_op_blit_t);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));

    return (pixels[0] | pixels[1] | pixels[2] | pixels[3]) != 0;
}

// Fills and copies an image with the maximum number of planes
void gd_blit_planes_test(int argc, char *argv[])
{
    gd_image_data_t data;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 1024, 0);
    assert_not_null(pool);
    gd_image_t src = gdCreateImage(dev, 32, 2, GD_COLOR_INDEX8);
    assert_not_null(src);
    gd_image_t dst = gdCreateImage(dev, 32, 2, GD_COLOR_INDEX8);
    assert_not_null(dst);

    gd_cmdbuf_t cb = begin(pool);
    gdCmdFillRect(cb, src, 0, 0, 16, 2, 0xa5);
    gdCmdFillRect(cb, src, 16, 0, 16, 2, 0x5a);
    gdCmdClearPixels(cb, dst);
    gdCmdCopyRect(cb, dst, 0, 0, src, 0, 0, 32, 2, GD_MINTERM_COPY);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));

    assert_ok(gdMapImage(dst, GD_MAP_RDONLY, &data));
    assert_ulong_eq(8, data.planeCount);
    for (int p = 0; p < 8; p++) {
        for (int y = 0; y < 2; y++) {
            const unsigned short* wp = (const unsigned short*)((const char*)data.plane[p] + y * data.bytesPerRow);

            assert_uint_eq((0xa5 & (1 << p)) ? 0xffff : 0, wp[0]);
            assert_uint_eq((0x5a & (1 << p)) ? 0xffff : 0, wp[1]);
        }
    }
    assert_ok(gdUnmapImage(dst));

    gdDestroyImage(src);
    gdDestroyImage(dst);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}

// The driver must skip blits that leave the image, or that refer to an image that doesn't
// exist.
void gd_blit_invalid_test(int argc, char *argv[])
{
    gd_image_data_t data;
    gd_op_blit_t op;
    gd_blit_constraints_t cons;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 256, 0);
    assert_not_null(pool);
    gd_image_t img = gdCreateImage(dev, 32, 4, GD_COLOR_INDEX1);
    assert_not_null(img);
    assert_ok(gdMapImage(img, GD_MAP_RW, &data));
    gd_image_t spr = gdCreateImage(dev, 16, 16, GD_RGB_SPRITE_2);
    assert_not_null(spr);

    init_raw_blit(&op, img);
    assert_true(run_raw_blit(dev, pool, &op, &data));

    // Descending
    op.bltcon1 = 0x0002;
    op.dstOffset = 14;
    assert_true(run_raw_blit(dev, pool, &op, &data));
    op.dstOffset = 10;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstOffset = 18;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // Before the start and after the end
    init_raw_blit(&op, img);
    op.dstOffset = -4;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstOffset = 4;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstOffset = 0x7ffffffe;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstOffset = -0x7ffffffe;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstOffset = 1;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // Too big for the image
    init_raw_blit(&op, img);
    op.height = 6;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.height = 1;
    op.width = 11;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // 0 is not valid
    init_raw_blit(&op, img);
    op.height = 0;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.width = 0;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.height = 4;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // The biggest height that the hardware supports, and one more row. The modulo makes
    // sure that the blit never leaves the first row of the image
    assert_ok(gdGetBlitConstraints(dev, &cons));
    printf("max blit: %d words, %d rows\n", cons.maxWidth, cons.maxHeight);
    assert_true(cons.maxWidth >= 64 && cons.maxHeight >= 1024);
    init_raw_blit(&op, img);
    op.dstModulo = -4;
    op.height = cons.maxHeight;
    assert_true(run_raw_blit(dev, pool, &op, &data));
    op.height = cons.maxHeight + 1;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // Modulo
    init_raw_blit(&op, img);
    op.dstModulo = 4;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstModulo = -32768;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstModulo = 32766;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // Missing images
    init_raw_blit(&op, img);
    op.dstImageId = 0;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstImageId = -1;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.dstImageId = ((struct gd_image*)spr)->img_d;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    init_raw_blit(&op, img);
    op.bltcon0 = 0x0500;
    assert_false(run_raw_blit(dev, pool, &op, &data));
    op.srcImageId = ((struct gd_image*)spr)->img_d;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // No planes
    init_raw_blit(&op, img);
    op.planeMask = 0xfe;
    assert_false(run_raw_blit(dev, pool, &op, &data));

    // Line mode and area fill are ignored. This still sets all pixels
    init_raw_blit(&op, img);
    op.bltcon1 = 0x0019;
    assert_true(run_raw_blit(dev, pool, &op, &data));
    for (int i = 0; i < 4; i++) {
        assert_true(((uint32_t*)data.plane[0])[i] == 0xffffffff);
    }

    // Too small
    gd_cmdbuf_t cb = begin(pool);
    ((gd_op_t*)((struct gd_cmdbuf*)cb)->base_addr)->opcode = GD_OP_BLIT;
    ((gd_op_t*)((struct gd_cmdbuf*)cb)->base_addr)->size = sizeof(gd_op_blit_t) - 4;
    errno = 0;
    assert_int_eq(-1, gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE));
    assert_int_eq(EINVAL, errno);
    gdReleaseCommandBuffer(cb);

    // Drawing to a sprite image has no effect
    cb = begin(pool);
    gdCmdClearPixels(cb, spr);
    gdCmdCopyRect(cb, img, 0, 0, spr, 0, 0, 16, 16, GD_MINTERM_COPY);
    assert_ptr_eq(((struct gd_cmdbuf*)cb)->base_addr, ((struct gd_cmdbuf*)cb)->next_addr);
    gdReleaseCommandBuffer(cb);

    gdDestroyImage(spr);
    assert_ok(gdUnmapImage(img));
    gdDestroyImage(img);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


#define GQ_BUFFERS  6

static void submit_slow_blits(gd_cmdpool_t _Nonnull pool, gd_image_t _Nonnull img, int count)
{
    gd_cmdbuf_t cb = begin(pool);

    for (int i = 0; i < count; i++) {
        gdCmdCopyRect(cb, img, 1, 1, img, 0, 0, 320, 200, GD_MINTERM_XOR);
    }
    submit(cb);
}

// Asynchronous execution on the graphics queue: order, waiting, draining and images that
// are destroyed while they are in use.
void gd_gfx_queue_test(int argc, char *argv[])
{
    gd_image_data_t data;
    gd_cmdbuf_t cbs[GQ_BUFFERS];
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, GQ_BUFFERS, 2048, 0);
    assert_not_null(pool);
    gd_image_t img = gdCreateImage(dev, 16, 1, GD_COLOR_INDEX3);
    assert_not_null(img);
    assert_ok(gdMapImage(img, GD_MAP_RDONLY, &data));

    // Executed in the order of submission. Many tiny blits
    for (int i = 0; i < 100; i++) {
        gd_cmdbuf_t cb = begin(pool);

        for (int j = 0; j < 20; j++) {
            gdCmdFillRect(cb, img, 0, 0, 16, 1, i + j);
        }
        submit(cb);

        if ((i % 10) == 9) {
            assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
            for (int p = 0; p < 3; p++) {
                assert_uint_eq((((i + 19) >> p) & 1) ? 0xffff : 0, *(uint16_t*)data.plane[p]);
            }
        }
    }
    assert_ok(gdUnmapImage(img));
    gdDestroyImage(img);


    // Destroy images right after they have been used
    for (int i = 0; i < 50; i++) {
        gd_image_t src = gdCreateImage(dev, 320, 200, GD_COLOR_INDEX2);
        assert_not_null(src);
        gd_image_t dst = gdCreateImage(dev, 320, 200, GD_COLOR_INDEX2);
        assert_not_null(dst);
        gd_cmdbuf_t cb = begin(pool);

        gdCmdFillRect(cb, src, 0, 0, 320, 200, 3);
        gdCmdCopyRect(cb, dst, 3, 0, src, 0, 0, 320, 200, GD_MINTERM_COPY);
        submit(cb);
        gdDestroyImage(src);
        gdDestroyImage(dst);
    }


    // All command buffers are available again after draining
    img = gdCreateImage(dev, 320, 200, GD_COLOR_INDEX2);
    assert_not_null(img);
    for (int i = 0; i < 50; i++) {
        for (int j = 0; j < GQ_BUFFERS; j++) {
            submit_slow_blits(pool, img, 10);
        }
        assert_ok(gdDrainQueue(dev, GD_GRAPHICS_QUEUE));
        for (int j = 0; j < GQ_BUFFERS; j++) {
            cbs[j] = gdAcquireCommandBuffer(pool, GD_NONBLOCK);
            assert_not_null(cbs[j]);
        }
        for (int j = 0; j < GQ_BUFFERS; j++) {
            gdReleaseCommandBuffer(cbs[j]);
        }
    }

    // The queue still works after draining
    submit_slow_blits(pool, img, 1);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));


    // Destroy the pool and the image while command buffers are executing
    for (int j = 0; j < GQ_BUFFERS; j++) {
        submit_slow_blits(pool, img, 10);
    }
    gdDestroyCommandBufferPool(pool);
    gdDestroyImage(img);
    gdDestroyDevice(dev);
}

// Terminates without cleaning up while the blitter is busy and the queue is full.
void gd_blit_exit_test(int argc, char *argv[])
{
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, GQ_BUFFERS, 2048, 0);
    assert_not_null(pool);
    gd_image_t img = gdCreateImage(dev, 320, 200, GD_COLOR_INDEX2);
    assert_not_null(img);

    for (int j = 0; j < GQ_BUFFERS; j++) {
        submit_slow_blits(pool, img, 20);
    }
    exit(0);
}


static long elapsed_us(const nanotime_t* _Nonnull t0)
{
    nanotime_t t1;

    assert_ok(clock_time(CLOCK_MONOTONIC, &t1));
    nanotime_sub(&t1, &t1, t0);
    return (long)t1.tv_sec * 1000000l + t1.tv_nsec / 1000l;
}

typedef struct box {
    short   x, y, color;
} box_t;

// Draws to the screen and measures the speed. Overwrites the text of the console.
// What it should look like: colored boxes that overlap each other. The whole picture then
// moves diagonally to the bottom right, one pixel at a time, and leaves black behind.
void gd_blit_screen_test(int argc, char *argv[])
{
    static box_t box[1000];
    nanotime_t t0;
    long us[7];
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 4096, GD_POOL_PREALLOCATE);
    assert_not_null(pool);
    gd_image_t fb = gdCreateFrontBufferImage(dev);
    assert_not_null(fb);
    const int w = ((struct gd_image*)fb)->width;
    const int h = ((struct gd_image*)fb)->height;

    // Not part of the measurements because rand() is slow
    for (int i = 0; i < 1000; i++) {
        box[i].x = rnd(-8, w);
        box[i].y = rnd(-8, h);
        box[i].color = rnd(0, 7);
    }

    // Clear the screen
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 20; i++) {
        gd_cmdbuf_t cb = begin(pool);
        gdCmdClearPixels(cb, fb);
        submit(cb);
    }
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    us[0] = elapsed_us(&t0) / 20;

    // Small boxes, 50 per command buffer. The clock has a resolution of about 17 ms. So
    // this has to run for a while
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 200; i++) {
        gd_cmdbuf_t cb = begin(pool);
        const box_t* bp = &box[(i % 20) * 50];
        for (int j = 0; j < 50; j++, bp++) {
            gdCmdFillRect(cb, fb, bp->x, bp->y, 8, 8, bp->color);
        }
        submit(cb);
    }
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    us[1] = elapsed_us(&t0) / 10000;

    // Big boxes
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 100; i++) {
        gd_cmdbuf_t cb = begin(pool);
        const box_t* bp = &box[i * 10];
        for (int j = 0; j < 10; j++, bp++) {
            gdCmdFillRect(cb, fb, bp->x, bp->y, 100, 50, bp->color);
        }
        submit(cb);
    }
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    us[2] = elapsed_us(&t0) / 1000;

    // Scroll
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 50; i++) {
        gd_cmdbuf_t cb = begin(pool);
        gdCmdCopyRect(cb, fb, 1, 1, fb, 0, 0, w, h, GD_MINTERM_COPY);
        gdCmdFillRect(cb, fb, 0, 0, w, 1, 0);
        gdCmdFillRect(cb, fb, 0, 0, 1, h, 0);
        submit(cb);
    }
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    us[3] = elapsed_us(&t0) / 50;

    // Parts of the 8x8 fill: recording only, and then also submitting. The driver has to
    // look at the commands but there are no planes to draw
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 200; i++) {
        gd_cmdbuf_t cb = begin(pool);
        const box_t* bp = &box[(i % 20) * 50];
        for (int j = 0; j < 50; j++, bp++) {
            gdCmdFillRect(cb, fb, bp->x, bp->y, 8, 8, bp->color);
        }
        gdReleaseCommandBuffer(cb);
    }
    us[4] = elapsed_us(&t0) / 10000;

    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 200; i++) {
        gd_cmdbuf_t cb = begin(pool);
        struct gd_cmdbuf* cbp = cb;
        const box_t* bp = &box[(i % 20) * 50];
        for (int j = 0; j < 50; j++, bp++) {
            gdCmdFillRect(cb, fb, bp->x, bp->y, 8, 8, bp->color);
        }
        for (gd_op_blit_t* op = (gd_op_blit_t*)cbp->base_addr; (char*)op < cbp->next_addr; op++) {
            op->planeMask = 0;
        }
        submit(cb);
    }
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    us[5] = elapsed_us(&t0) / 10000;

    // Unaligned 16x16 copy
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 100; i++) {
        gd_cmdbuf_t cb = begin(pool);
        for (int j = 0; j < 50; j++) {
            gdCmdCopyRect(cb, fb, 101 + (j & 7), 50, fb, 205, 50, 16, 16, GD_MINTERM_COPY);
        }
        submit(cb);
    }
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    us[6] = elapsed_us(&t0) / 5000;

    printf("clear screen: %ld us\n8x8 fill: %ld us\n100x50 fill: %ld us\nscroll screen: %ld us\n", us[0], us[1], us[2], us[3]);
    printf("8x8 fill, recording only: %ld us\n8x8 fill, nothing drawn: %ld us\n16x16 copy: %ld us\n", us[4], us[5], us[6]);

    gdDestroyImage(fb);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}
