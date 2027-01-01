// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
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


#define LT_PLANES   2

// An image that stays mapped all the time and a copy of its pixels in regular memory. The
// CPU executes all commands on the copy.
typedef struct lt_image {
    gd_image_t      img;
    gd_image_data_t data;
    int             width;
    int             height;
    size_t          plane_size;
    unsigned char*  shadow[LT_PLANES];
} lt_image_t;

static const int g_minterms[] = {
    GD_MINTERM_COPY, GD_MINTERM_COPY_NOT, GD_MINTERM_AND, GD_MINTERM_AND_NOT, GD_MINTERM_OR, GD_MINTERM_XOR
};


static int rnd(int lo, int hi)
{
    return lo + rand() % (hi - lo + 1);
}

static void lt_create(lt_image_t* _Nonnull self, gd_device_t _Nonnull dev, int width, int height, gd_pixfmt_t format)
{
    memset(self, 0, sizeof(lt_image_t));
    self->width = width;
    self->height = height;
    self->img = gdCreateImage(dev, width, height, format);
    assert_not_null(self->img);
    assert_ok(gdMapImage(self->img, GD_MAP_RW, &self->data));
    assert_true(self->data.planeCount <= LT_PLANES);
    self->plane_size = self->data.bytesPerRow * height;

    for (size_t p = 0; p < self->data.planeCount; p++) {
        self->shadow[p] = malloc(self->plane_size);
        assert_not_null(self->shadow[p]);
        for (size_t i = 0; i < self->plane_size; i++) {
            self->shadow[p][i] = (unsigned char)(rand() >> 4);
        }
        memcpy(self->data.plane[p], self->shadow[p], self->plane_size);
    }
}

static void lt_destroy(lt_image_t* _Nonnull self)
{
    for (size_t p = 0; p < self->data.planeCount; p++) {
        free(self->shadow[p]);
    }
    assert_ok(gdUnmapImage(self->img));
    gdDestroyImage(self->img);
}

static bool lt_is_equal(const lt_image_t* _Nonnull self)
{
    for (size_t p = 0; p < self->data.planeCount; p++) {
        if (memcmp(self->data.plane[p], self->shadow[p], self->plane_size)) {
            return false;
        }
    }
    return true;
}

static void cpu_plot(lt_image_t* _Nonnull self, int x, int y, int color, int minterm)
{
    if (x < 0 || x >= self->width || y < 0 || y >= self->height) {
        return;
    }

    const size_t offset = y * self->data.bytesPerRow + (x >> 3);
    const unsigned char mask = 0x80 >> (x & 7);

    for (size_t p = 0; p < self->data.planeCount; p++) {
        unsigned char* bp = &self->shadow[p][offset];
        const int s = (color >> p) & 1;
        const int d = ((*bp & mask) != 0) ? 1 : 0;

        if ((minterm >> (4 + s * 2 + d)) & 1) {
            *bp |= mask;
        }
        else {
            *bp &= ~mask;
        }
    }
}

// Draws all pixels, also those outside of the image
static void cpu_line(lt_image_t* _Nonnull self, int x0, int y0, int x1, int y1, int color, int minterm)
{
    if (y0 > y1) {
        int tmp = x0; x0 = x1; x1 = tmp;
        tmp = y0; y0 = y1; y1 = tmp;
    }

    const int dx = abs(x1 - x0), dy = y1 - y0;
    const int sx = (x1 < x0) ? -1 : 1;
    int err = (dx >= dy) ? 2*dy - dx : 2*dx - dy;

    for (;;) {
        cpu_plot(self, x0, y0, color, minterm);

        if (dx >= dy) {
            if (x0 == x1) {
                break;
            }
            if (err >= 0) {
                y0++;
                err -= 2*dx;
            }
            x0 += sx;
            err += 2*dy;
        }
        else {
            if (y0 == y1) {
                break;
            }
            if (err >= 0) {
                x0 += sx;
                err -= 2*dy;
            }
            y0++;
            err += 2*dx;
        }
    }
}

static void cpu_rect(lt_image_t* _Nonnull self, int x, int y, int width, int height, int lineWidth, int color, int minterm)
{
    for (int yi = 0; yi < height; yi++) {
        for (int xi = 0; xi < width; xi++) {
            if (xi < lineWidth || xi >= width - lineWidth || yi < lineWidth || yi >= height - lineWidth) {
                cpu_plot(self, x + xi, y + yi, color, minterm);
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

static void check_line(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, lt_image_t* _Nonnull dst, int x0, int y0, int x1, int y1, int color, int minterm)
{
    const gd_line_attrs_t attrs = {color, minterm};
    gd_cmdbuf_t cb = begin(pool);

    gdCmdDrawLine(cb, dst->img, x0, y0, x1, y1, &attrs);
    submit(cb);
    cpu_line(dst, x0, y0, x1, y1, color, minterm);

    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    if (!lt_is_equal(dst)) {
        printf("line: image %dx%d, %d,%d -> %d,%d, color %d, minterm $%x\n", dst->width, dst->height, x0, y0, x1, y1, color, minterm);
        assert_true(false);
    }
}

// Compares lines with the same lines drawn by the CPU
void gd_line_test(int argc, char *argv[])
{
    lt_image_t a;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 512, 0);
    assert_not_null(pool);


    // All directions, from the center of a square to its border
    lt_create(&a, dev, 41, 41, GD_COLOR_INDEX2);
    for (int i = 0; i <= 40; i++) {
        check_line(dev, pool, &a, 20, 20, i, 0, 3, GD_MINTERM_XOR);
        check_line(dev, pool, &a, 20, 20, i, 40, 2, GD_MINTERM_COPY);
        check_line(dev, pool, &a, 20, 20, 0, i, 1, GD_MINTERM_XOR);
        check_line(dev, pool, &a, 40, i, 20, 20, 0, GD_MINTERM_COPY);
    }
    lt_destroy(&a);


    // Random lines. Many of them are partially or completely outside of the image
    for (int i = 0; i < 20; i++) {
        lt_create(&a, dev, rnd(1, 200), rnd(1, 120), GD_COLOR_INDEX2);

        for (int j = 0; j < 40; j++) {
            const int w = a.width, h = a.height;
            const int border = (j & 1) ? w : 0;

            check_line(dev, pool, &a, rnd(-border, w - 1 + border), rnd(-border, h - 1 + border),
                rnd(-border, w - 1 + border), rnd(-border, h - 1 + border), rnd(0, 3), g_minterms[rnd(0, 5)]);
        }
        lt_destroy(&a);
    }


    // XOR with color 0 doesn't change anything. So nothing is recorded
    const gd_line_attrs_t attrs = {0, GD_MINTERM_XOR};
    lt_create(&a, dev, 32, 32, GD_COLOR_INDEX2);
    gd_cmdbuf_t cb = begin(pool);
    gdCmdDrawLine(cb, a.img, 0, 0, 31, 20, &attrs);
    gdCmdDrawLine(cb, a.img, 0, 0, 31, 0, &attrs);
    assert_ptr_eq(((struct gd_cmdbuf*)cb)->base_addr, ((struct gd_cmdbuf*)cb)->next_addr);
    gdReleaseCommandBuffer(cb);
    lt_destroy(&a);


    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}

// Long lines: a big image, lines that are split up like on OCS, and lines that are much
// longer than the image.
void gd_line_big_test(int argc, char *argv[])
{
    static const int big[][4] = {
        {-8000, -7000, 8383, 9000},
        {16383, -900, 0, 1000},
        {-15000, 100, 1383, 101},
        {500, -15000, 501, 1383},
        {-7641, 8742, 8742, -7641}
    };
    lt_image_t a;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 2048, 0);
    assert_not_null(pool);
    struct gd_cmdpool* pp = pool;
    const int max_length = pp->max_tile_height;

    lt_create(&a, dev, 1100, 1040, GD_COLOR_INDEX1);
    for (int i = 0; i < 2; i++) {
        pp->max_tile_height = (i == 0) ? max_length : 100;

        check_line(dev, pool, &a, 0, 0, 1099, 1039, 1, GD_MINTERM_XOR);
        check_line(dev, pool, &a, 1099, 3, 0, 1036, 1, GD_MINTERM_XOR);
        check_line(dev, pool, &a, 0, 1039, 1099, 1037, 1, GD_MINTERM_XOR);
        check_line(dev, pool, &a, 1098, 0, 1099, 1039, 1, GD_MINTERM_XOR);
        for (size_t j = 0; j < sizeof(big) / sizeof(big[0]); j++) {
            check_line(dev, pool, &a, big[j][0], big[j][1], big[j][2], big[j][3], 1, GD_MINTERM_XOR);
        }
        for (int j = 0; j < 10; j++) {
            check_line(dev, pool, &a, rnd(-500, 1600), rnd(-500, 1600), rnd(-500, 1600), rnd(-500, 1600), 1, GD_MINTERM_XOR);
        }
    }


    // Too long. Nothing is recorded
    const gd_line_attrs_t attrs = {1, GD_MINTERM_COPY};
    gd_cmdbuf_t cb = begin(pool);
    gdCmdDrawLine(cb, a.img, 0, 0, 16384, 100, &attrs);
    gdCmdDrawLine(cb, a.img, 100, 16384, 0, 0, &attrs);
    gdCmdDrawLine(cb, a.img, -0x7fffffff - 1, 0, 0x7fffffff, 100, &attrs);
    assert_ptr_eq(((struct gd_cmdbuf*)cb)->base_addr, ((struct gd_cmdbuf*)cb)->next_addr);
    gdReleaseCommandBuffer(cb);


    lt_destroy(&a);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}

// Compares horizontal lines, vertical lines and outlines with the same operation done by the
// CPU.
void gd_line_rect_test(int argc, char *argv[])
{
    lt_image_t a;
    gd_hvline_attrs_t attrs;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 512, 0);
    assert_not_null(pool);

    lt_create(&a, dev, 100, 60, GD_COLOR_INDEX2);
    for (int i = 0; i < 400; i++) {
        const int x = rnd(-20, 110), y = rnd(-20, 70);
        const int w = rnd(0, 90), h = rnd(0, 50);
        gd_cmdbuf_t cb = begin(pool);

        attrs.color = rnd(0, 3);
        attrs.lineWidth = (i % 20 == 0) ? 0 : rnd(1, (i & 1) ? 3 : 30);
        attrs.minterm = g_minterms[rnd(0, 5)];

        switch (i & 3) {
            case 0:
                gdCmdDrawHLine(cb, a.img, x, y, w, &attrs);
                cpu_rect(&a, x, y, w, attrs.lineWidth, 100, attrs.color, attrs.minterm);
                break;

            case 1:
                gdCmdDrawVLine(cb, a.img, x, y, h, &attrs);
                cpu_rect(&a, x, y, attrs.lineWidth, h, 100, attrs.color, attrs.minterm);
                break;

            default:
                gdCmdDrawRect(cb, a.img, x, y, w, h, &attrs);
                cpu_rect(&a, x, y, w, h, attrs.lineWidth, attrs.color, attrs.minterm);
                break;
        }
        submit(cb);

        assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
        if (!lt_is_equal(&a)) {
            printf("rect: case %d, %d,%d %dx%d, line width %d, color %d, minterm $%x\n", i & 3, x, y, w, h, attrs.lineWidth, attrs.color, attrs.minterm);
            assert_true(false);
        }
    }


    // An outline is gone after the second time
    attrs.color = 3;
    attrs.lineWidth = 2;
    attrs.minterm = GD_MINTERM_XOR;
    gd_cmdbuf_t cb = begin(pool);
    gdCmdDrawRect(cb, a.img, 7, 5, 60, 40, &attrs);
    gdCmdDrawRect(cb, a.img, 7, 5, 60, 40, &attrs);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    assert_true(lt_is_equal(&a));

    lt_destroy(&a);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


// Executes a line command and returns true if it has changed the image
static bool run_raw_line(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, const gd_op_line_t* _Nonnull op, const lt_image_t* _Nonnull a)
{
    gd_cmdbuf_t cb = begin(pool);
    struct gd_cmdbuf* cbp = cb;

    memcpy(a->data.plane[0], a->shadow[0], a->plane_size);
    memcpy(cbp->next_addr, op, sizeof(gd_op_line_t));
    cbp->next_addr += sizeof(gd_op_line_t);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));

    return !lt_is_equal(a);
}

// The driver must skip lines that leave the image and lines with invalid values
void gd_line_invalid_test(int argc, char *argv[])
{
    static const gd_line_attrs_t attrs = {1, GD_MINTERM_XOR};
    lt_image_t a;
    gd_op_line_t good, op;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 256, 0);
    assert_not_null(pool);

    lt_create(&a, dev, 64, 64, GD_COLOR_INDEX1);
    gd_cmdbuf_t cb = begin(pool);
    gdCmdDrawLine(cb, a.img, 10, 5, 60, 50, &attrs);
    memcpy(&good, ((struct gd_cmdbuf*)cb)->base_addr, sizeof(good));
    gdReleaseCommandBuffer(cb);
    assert_int_eq(GD_OP_LINE, good.op.opcode);
    assert_int_eq(51, good.height);
    assert_true(run_raw_line(dev, pool, &good, &a));

    // Leaves the image on the right side, at the top and at the bottom
    op = good;
    op.height = 54;
    assert_true(run_raw_line(dev, pool, &op, &a));
    op.height = 55;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.bltcon1 |= 0x0008;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.dstOffset += 14 * 8;
    assert_false(run_raw_line(dev, pool, &op, &a));

    // Starts outside of the image
    op = good;
    op.dstOffset = -8;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op.dstOffset = 64 * 8;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op.dstOffset = 1;
    assert_false(run_raw_line(dev, pool, &op, &a));

    // Size
    op = good;
    op.height = 0;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.width = 3;
    assert_false(run_raw_line(dev, pool, &op, &a));

    // Modulos, accumulator and sign
    op = good;
    op.bltcmod = 10;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.bltdmod = -8;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.bltamod = 2;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.bltbmod = 0;
    op.bltamod = 0;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.bltaptl = op.bltbmod;
    assert_false(run_raw_line(dev, pool, &op, &a));
    op = good;
    op.bltcon1 ^= 0x0040;
    assert_false(run_raw_line(dev, pool, &op, &a));

    // Image
    op = good;
    op.dstImageId = 0;
    assert_false(run_raw_line(dev, pool, &op, &a));

    lt_destroy(&a);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


static void sleep_ms(int ms)
{
    nanotime_t delay;

    nanotime_from_ms(&delay, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
}

static long elapsed_us(const nanotime_t* _Nonnull t0)
{
    nanotime_t t1;

    assert_ok(clock_time(CLOCK_MONOTONIC, &t1));
    nanotime_sub(&t1, &t1, t0);
    return (long)t1.tv_sec * 1000000l + t1.tv_nsec / 1000l;
}

// Draws to the screen and measures the speed. Overwrites the text of the console.
// What it should look like: nested outlines that touch all 4 edges of the screen, and lines
// from the center of the screen to all of its edges. The picture disappears after 5 seconds
// and the results are printed.
void gd_line_screen_test(int argc, char *argv[])
{
    gd_line_attrs_t attrs = {7, GD_MINTERM_XOR};
    gd_hvline_attrs_t rect_attrs = {7, 1, GD_MINTERM_XOR};
    nanotime_t t0;
    long us[5];
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 4096, GD_POOL_PREALLOCATE);
    assert_not_null(pool);
    gd_image_t fb = gdCreateFrontBufferImage(dev);
    assert_not_null(fb);
    const int w = ((struct gd_image*)fb)->width;
    const int h = ((struct gd_image*)fb)->height;

    gd_cmdbuf_t cb = begin(pool);
    gdCmdClearPixels(cb, fb);
    submit(cb);

    // An even number of XORs. So nothing is left on the screen
    for (int i = 0; i < 5; i++) {
        assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
        assert_ok(clock_time(CLOCK_MONOTONIC, &t0));

        for (int j = 0; j < 100; j++) {
            cb = begin(pool);
            for (int k = 0; k < 20; k++) {
                switch (i) {
                    case 0:     gdCmdDrawLine(cb, fb, 100, 50, 115, 60, &attrs); break;
                    case 1:     gdCmdDrawLine(cb, fb, 100, 50, 199, 110, &attrs); break;
                    case 2:     gdCmdDrawRect(cb, fb, 100, 50, 32, 16, &rect_attrs); break;
                    case 3:     gdCmdDrawRect(cb, fb, 100, 50, 100, 50, &rect_attrs); break;
                    default:    gdCmdDrawLine(cb, fb, 100, 50, 199, 110, &attrs); break;
                }
            }
            if (i < 4) {
                submit(cb);
            }
            else {
                gdReleaseCommandBuffer(cb);
            }
        }
        assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
        us[i] = elapsed_us(&t0) / 2000;
    }


    // The picture
    attrs.minterm = GD_MINTERM_COPY;
    rect_attrs.minterm = GD_MINTERM_COPY;
    cb = begin(pool);
    for (int i = 0; i < 4; i++) {
        rect_attrs.color = 1 + i;
        rect_attrs.lineWidth = 1 + i;
        gdCmdDrawRect(cb, fb, i * 8, i * 8, w - i * 16, h - i * 16, &rect_attrs);
    }
    submit(cb);

    cb = begin(pool);
    for (int i = 0; i <= 16; i++) {
        attrs.color = 1 + i % 7;
        gdCmdDrawLine(cb, fb, w / 2, h / 2, i * (w - 1) / 16, 0, &attrs);
        gdCmdDrawLine(cb, fb, w / 2, h / 2, i * (w - 1) / 16, h - 1, &attrs);
        gdCmdDrawLine(cb, fb, w / 2, h / 2, 0, i * (h - 1) / 16, &attrs);
        gdCmdDrawLine(cb, fb, w / 2, h / 2, w - 1, i * (h - 1) / 16, &attrs);
    }
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    sleep_ms(5000);


    // Remove the picture first because it would cover the text. The console doesn't know that
    // there is something on the screen. So it may not clear all planes
    cb = begin(pool);
    gdCmdClearPixels(cb, fb);
    submit(cb);
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));

    printf("\033[2J\033[H16 pixel line: %ld us\n100 pixel line: %ld us\n32x16 outline: %ld us\n100x50 outline: %ld us\n", us[0], us[1], us[2], us[3]);
    printf("line, recording only: %ld us\n", us[4]);

    gdDestroyImage(fb);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}
