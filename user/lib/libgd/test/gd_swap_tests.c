// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include <gd/gd.h>
#include <gd/display.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include "asserts.h"

// The console doesn't draw anything while the display mode is double buffered. So the message
// of an assertion would be invisible, and the screen would stay like this. This remembers the
// first line that fails instead. It is reported after the display mode was switched back.
static int g_failed_line;

#define CHECK(cond) \
if (!(cond) && g_failed_line == 0) { g_failed_line = __LINE__; }

static void sleep_ms(int ms)
{
    nanotime_t delay;

    nanotime_from_ms(&delay, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
}

static long elapsed_ms(const nanotime_t* _Nonnull t0)
{
    nanotime_t t1;

    clock_time(CLOCK_MONOTONIC, &t1);
    nanotime_sub(&t1, &t1, t0);
    return (long)t1.tv_sec * 1000l + t1.tv_nsec / 1000000l;
}

// Asks the console to switch to the display mode and waits until this has happened. Returns
// false if the display mode doesn't change.
static bool switch_mode(gd_device_t _Nonnull dev, const gd_display_mode_t* _Nonnull mode, bool is_double_buffered)
{
    gd_display_mode_t cur;
    gd_display_params_t params;

    if (is_double_buffered) {
        printf("\033[=%d;%d;%d;2z\033[?25l", mode->width, mode->height, mode->pixelFormat);
    }
    else {
        printf("\033[=%d;%d;%dz\033[?25h", mode->width, mode->height, mode->pixelFormat);
    }
    fflush(stdout);

    for (int i = 0; i < 100; i++) {
        if (gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &cur) == 0
            && gdGetDisplayInfo(dev, GD_DISPLAY_PARAMS, &params) == 0
            && cur.width == mode->width && cur.height == mode->height && cur.pixelFormat == mode->pixelFormat
            && ((params.capabilities & GD_CAP_DOUBLE_BUFFERED) != 0) == is_double_buffered) {
            // The console still has to do its own work
            sleep_ms(200);
            return true;
        }
        sleep_ms(20);
    }
    return false;
}

// Fills the image 'count' times. The color of the last one is 'color'. All other ones have
// different colors.
static void fill(gd_cmdpool_t _Nonnull pool, gd_image_t _Nonnull img, const gd_display_mode_t* _Nonnull mode, int color, int count)
{
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);

    CHECK(cb != NULL);
    if (cb) {
        gdCmdBegin(cb);
        for (int i = count - 1; i >= 0; i--) {
            gdCmdFillRect(cb, img, 0, 0, mode->width, mode->height, (color + i) & 7);
        }
        gdCmdEnd(cb);
        CHECK(gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE) == 0);
    }
}

static void swap(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, int count)
{
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);

    CHECK(cb != NULL);
    if (cb) {
        gdCmdBegin(cb);
        for (int i = 0; i < count; i++) {
            gdCmdSwapBuffers(cb);
        }
        gdCmdEnd(cb);
        CHECK(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE) == 0);
        CHECK(gdWaitQueue(dev, GD_VBL_QUEUE) == 0);
    }
}

// Returns true if all pixels have the color 'color'
static bool is_filled(gd_image_t _Nonnull img, const gd_display_mode_t* _Nonnull mode, int color)
{
    gd_image_data_t data;
    bool r = true;

    if (gdMapImage(img, GD_MAP_RDONLY, &data) != 0) {
        return false;
    }

    for (size_t p = 0; p < data.planeCount; p++) {
        const unsigned char expected = (color & (1 << p)) ? 0xff : 0x00;
        const unsigned char* bp = data.plane[p];

        for (size_t i = 0; i < data.bytesPerRow * mode->height; i++) {
            if (bp[i] != expected) {
                r = false;
            }
        }
    }

    return (gdUnmapImage(img) == 0) ? r : false;
}

static void check_params(gd_device_t _Nonnull dev, const gd_display_mode_t* _Nonnull mode)
{
    gd_display_params_t params;

    for (int i = 0; i < 8; i++) {
        memset(&params, 0, sizeof(params));
        switch (i) {
            case 0: params.overlayPixelFormat = GD_COLOR_INDEX3; break;
            case 1: params.panWidth = 1024; break;
            case 2: params.panHeight = 1024; break;
            case 3: params.overscanWidth = 16; break;
            case 4: params.overscanHeight = 16; break;
            case 5: params.capabilities = GD_CAP_GENLOCK; break;
            case 6: params.capabilities = GD_CAP_DOUBLE_BUFFERED | GD_CAP_GENLOCK; break;
            default: params.capabilities = 0x10000; break;
        }
        errno = 0;
        assert_int_eq(-1, gdDisplayMode(dev, mode, &params, GD_CHECK));
        assert_int_eq(ENOTSUP, errno);
    }

    memset(&params, 0, sizeof(params));
    assert_ok(gdDisplayMode(dev, mode, &params, GD_CHECK));
    params.capabilities = GD_CAP_DOUBLE_BUFFERED | GD_CAP_SPRITES | GD_CAP_CURSOR;
    assert_ok(gdDisplayMode(dev, mode, &params, GD_CHECK));
}

static void check_swaps(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, const gd_display_mode_t* _Nonnull mode, gd_image_t _Nonnull front, gd_image_t _Nonnull back)
{
    gd_image_data_t f0, b0, f1, b1;
    nanotime_t t0;

    // These belong to the device
    errno = 0;
    CHECK(gdDestroyImage(front) == -1 && errno == EINVAL);
    errno = 0;
    CHECK(gdDestroyImage(back) == -1 && errno == EINVAL);
    CHECK(gdGetFrontBufferImage(dev) == front);
    CHECK(gdGetBackBufferImage(dev) == back);
    CHECK(is_filled(front, mode, 0));
    CHECK(is_filled(back, mode, 0));

    // The names after one and after two swaps
    fill(pool, back, mode, 1, 1);
    fill(pool, front, mode, 2, 1);
    CHECK(gdWaitQueue(dev, GD_GRAPHICS_QUEUE) == 0);
    CHECK(is_filled(front, mode, 2));
    CHECK(is_filled(back, mode, 1));
    swap(dev, pool, 1);
    CHECK(is_filled(front, mode, 1));
    CHECK(is_filled(back, mode, 2));
    swap(dev, pool, 2);
    CHECK(is_filled(front, mode, 1));
    CHECK(is_filled(back, mode, 2));
    swap(dev, pool, 1);
    CHECK(is_filled(front, mode, 2));
    CHECK(is_filled(back, mode, 1));

    // A mapping belongs to the memory and not to the name
    memset(&f0, 0, sizeof(f0));
    memset(&b0, 0, sizeof(b0));
    CHECK(gdMapImage(front, GD_MAP_RW, &f0) == 0);
    CHECK(gdMapImage(back, GD_MAP_RW, &b0) == 0);
    CHECK(f0.plane[0] != b0.plane[0]);
    swap(dev, pool, 1);
    CHECK(gdUnmapImage(front) == 0);
    errno = 0;
    CHECK(gdDisplayMode(dev, mode, NULL, GD_APPLY) == -1 && errno == EBUSY);
    CHECK(gdUnmapImage(back) == 0);
    memset(&f1, 0, sizeof(f1));
    memset(&b1, 0, sizeof(b1));
    CHECK(gdMapImage(front, GD_MAP_RW, &f1) == 0);
    CHECK(gdMapImage(back, GD_MAP_RW, &b1) == 0);
    CHECK(f1.plane[0] == b0.plane[0] && b1.plane[0] == f0.plane[0]);
    CHECK(gdUnmapImage(front) == 0);
    CHECK(gdUnmapImage(back) == 0);

    // The swap waits until the blitter is done
    for (int i = 0; i < 3; i++) {
        fill(pool, back, mode, 3 + i, 40);
        swap(dev, pool, 1);
        CHECK(is_filled(front, mode, 3 + i));
    }

    // One swap per vertical blank: 50 are 1000 ms with PAL and 834 ms with NTSC
    clock_time(CLOCK_MONOTONIC, &t0);
    swap(dev, pool, 50);
    const long ms = elapsed_ms(&t0);
    CHECK(ms >= 780 && ms <= 1300);
}

// Checks the names of the front and back buffer, that a swap waits for the blitter and that
// there is one swap per vertical blank. Shows full screen colors that change for about 10
// seconds.
// Needs to run on the console because it uses a control sequence of the console.
void gd_swap_test(int argc, char *argv[])
{
    gd_display_mode_t mode;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 4096, 0);
    assert_not_null(pool);

    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &mode));
    check_params(dev, &mode);

    // A swap has no effect without double buffering
    gd_image_t front = gdGetFrontBufferImage(dev);
    assert_null(gdGetBackBufferImage(dev));
    errno = 0;
    assert_int_eq(-1, gdDestroyImage(front));
    assert_int_eq(EINVAL, errno);
    g_failed_line = 0;
    swap(dev, pool, 3);
    assert_int_eq(0, g_failed_line);


    const bool has_switched = switch_mode(dev, &mode, true);
    gd_image_t back = gdGetBackBufferImage(dev);

    if (has_switched && back) {
        check_swaps(dev, pool, &mode, front, back);
    }
    const bool is_back = switch_mode(dev, &mode, false);


    if (g_failed_line != 0) {
        printf("%s:%d: check failed\n", __FILE__, g_failed_line);
    }
    assert_true(has_switched);
    assert_not_null(back);
    assert_int_eq(0, g_failed_line);
    assert_true(is_back);

    // The image object still exists, but there is no back buffer anymore
    assert_null(gdGetBackBufferImage(dev));
    errno = 0;
    assert_int_eq(-1, gdDestroyImage(back));
    assert_int_eq(EINVAL, errno);

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


// Used by the sprite 4
#define ANIM_SPR_CLR    25
#define ANIM_TIME       4000

typedef struct anim_mode {
    int width;
    int is_laced;
    int format;
    int pictures_per_sec;   // -1 -> doesn't exist or not enough memory
} anim_mode_t;

static void animate(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull gfxPool, gd_cmdpool_t _Nonnull vblPool, gd_sprite_t _Nonnull spr, const gd_display_mode_t* _Nonnull mode, anim_mode_t* _Nonnull ap)
{
    // The color of the current picture is white. The other one is red
    static const gd_rgb32_t clr[2][2] = {
        {GD_RGB32_MAKE(0xff, 0xff, 0xff), GD_RGB32_MAKE(0xff, 0, 0)},
        {GD_RGB32_MAKE(0xff, 0, 0), GD_RGB32_MAKE(0xff, 0xff, 0xff)}
    };
    gd_image_t back = gdGetBackBufferImage(dev);
    gd_sprite_constraints_t cons;
    nanotime_t t0;
    const int w = mode->width;
    const int h = mode->height;
    const int bar = w / 8;
    const int step = w / 80;
    int old_x[2] = {0, 0};
    int x = 0;
    int dx = step;
    int n = 0;

    if (back == NULL || gdGetSpriteConstraints(dev, &cons) != 0) {
        return;
    }
    const int spr_x = (bar - (16 << cons.xShift)) / 2;
    const int spr_y = (h - (16 << cons.yShift)) / 2;

    clock_time(CLOCK_MONOTONIC, &t0);
    for (;;) {
        // There is only one buffer. So this waits until the previous swap is done
        gd_cmdbuf_t vb = gdAcquireCommandBuffer(vblPool, 0);
        gd_cmdbuf_t cb = gdAcquireCommandBuffer(gfxPool, 0);
        const int i = n & 1;

        if (vb == NULL || cb == NULL) {
            break;
        }

        // The back buffer contains the picture before the last one
        gdCmdBegin(cb);
        gdCmdFillRect(cb, back, old_x[i], 0, bar, h, 0);
        gdCmdFillRect(cb, back, x, 0, bar, h, 1 + i);
        gdCmdEnd(cb);
        gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE);

        gdCmdBegin(vb);
        gdCmdSwapBuffers(vb);
        gdCmdClut(vb, 1, 2, clr[i]);
        gdCmdMoveSprite(vb, spr, x + spr_x, spr_y);
        gdCmdEnd(vb);
        gdSubmitCommandBuffer(vb, GD_VBL_QUEUE);

        old_x[i] = x;
        if (x + dx < 0 || x + dx > w - bar) {
            dx = -dx;
        }
        x += dx;
        n++;

        const long ms = elapsed_ms(&t0);
        if (ms >= ANIM_TIME) {
            ap->pictures_per_sec = (int)(n * 1000l / ms);
            break;
        }
    }
    gdWaitQueue(dev, GD_GRAPHICS_QUEUE);
    gdWaitQueue(dev, GD_VBL_QUEUE);
}

// Shows an animation in different display modes, for 4 seconds each. What it should look
// like: a white bar that is as high as the screen and moves from left to right and back,
// with a blue box in its center.
// - the edges of the bar are straight lines without steps. Interlaced modes: every second row
//   may be shifted, because every field shows a new picture
// - the bar never flashes red: the colors change together with the swap
// - the box never leaves the center: the sprite moves together with the swap
// Needs to run on the console because it uses a control sequence of the console.
void gd_swap_anim_test(int argc, char *argv[])
{
    static anim_mode_t modes[] = {
        {320, 0, GD_COLOR_INDEX4, -1},
        {640, 0, GD_COLOR_INDEX3, -1},
        {640, 1, GD_COLOR_INDEX3, -1},
        {320, 0, GD_COLOR_INDEX8, -1},
        {640, 1, GD_COLOR_INDEX8, -1},
        {1280, 0, GD_COLOR_INDEX4, -1}
    };
    static uint16_t box[16];
    static const uint16_t blank[16];
    static const gd_rgb32_t box_clr = GD_RGB32_MAKE(0, 0, 0xff);
    const void* planes[2] = {box, blank};
    const int nmodes = sizeof(modes) / sizeof(modes[0]);
    gd_rgb32_t old_clr[2], old_box_clr;
    gd_display_mode_t old_mode, mode;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t gfxPool = gdCreateCommandBufferPool(dev, 2, 512, GD_POOL_PREALLOCATE);
    assert_not_null(gfxPool);
    gd_cmdpool_t vblPool = gdCreateCommandBufferPool(dev, 1, 512, GD_POOL_PREALLOCATE);
    assert_not_null(vblPool);
    gd_sprite_t spr = gdAcquireSprite(dev, 4);
    assert_not_null(spr);
    gd_image_t img = gdCreateImage(dev, 16, 16, GD_RGB_SPRITE_2);
    assert_not_null(img);

    memset(box, 0xff, sizeof(box));
    assert_ok(gdWritePixels(img, planes, sizeof(uint16_t), GD_COLOR_INDEX2));
    assert_ok(gdGetClut(dev, 1, 2, old_clr));
    assert_ok(gdGetClut(dev, ANIM_SPR_CLR, 1, &old_box_clr));
    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &old_mode));
    const bool is_pal = (old_mode.height == 256 || old_mode.height == 512);

    gd_cmdbuf_t cb = gdAcquireCommandBuffer(vblPool, 0);
    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdBindSpriteImage(cb, spr, img);
    gdCmdClut(cb, ANIM_SPR_CLR, 1, &box_clr);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));


    for (int i = 0; i < nmodes; i++) {
        anim_mode_t* ap = &modes[i];
        const int height = ((is_pal) ? 256 : 200) << ap->is_laced;

        for (int k = 0; gdEnumDisplayModes(dev, k, &mode); k++) {
            if (mode.width == ap->width && mode.height == height && mode.pixelFormat == ap->format) {
                if (switch_mode(dev, &mode, true)) {
                    animate(dev, gfxPool, vblPool, spr, &mode, ap);
                }
                break;
            }
        }
    }


    gdReleaseSprite(spr);
    gdDestroyImage(img);
    cb = gdAcquireCommandBuffer(vblPool, 0);
    if (cb) {
        gdCmdBegin(cb);
        gdCmdClut(cb, 1, 2, old_clr);
        gdCmdClut(cb, ANIM_SPR_CLR, 1, &old_box_clr);
        gdCmdEnd(cb);
        gdSubmitCommandBuffer(cb, GD_VBL_QUEUE);
        gdWaitQueue(dev, GD_VBL_QUEUE);
    }
    const bool is_back = switch_mode(dev, &old_mode, false);

    for (int i = 0; i < nmodes; i++) {
        const anim_mode_t* ap = &modes[i];

        printf("%d x %d, format %d: ", ap->width, ((is_pal) ? 256 : 200) << ap->is_laced, ap->format);
        if (ap->pictures_per_sec >= 0) {
            printf("%d pictures/s\n", ap->pictures_per_sec);
        }
        else {
            printf("skipped\n");
        }
    }
    assert_true(is_back);
    assert_true(modes[0].pictures_per_sec > 0);

    gdDestroyCommandBufferPool(vblPool);
    gdDestroyCommandBufferPool(gfxPool);
    gdDestroyDevice(dev);
}
