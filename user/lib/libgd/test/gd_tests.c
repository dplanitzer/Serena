// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <gd/gd.h>
#include <gd/display.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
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
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 64, 0);
    assert_not_null(pool);
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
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

    gdDestroyCommandBufferPool(pool);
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

// Submits 'cb', which must be the only command buffer of 'pool', and acquires it again
static void assert_well_formed(gd_cmdpool_t _Nonnull pool, gd_cmdbuf_t _Nonnull cb, int queue_id)
{
    assert_ok(gdSubmitCommandBuffer(cb, queue_id));
    assert_ptr_eq(cb, gdAcquireCommandBuffer(pool, 0));
}

static void assert_malformed(gd_cmdbuf_t _Nonnull cb, int queue_id)
{
    errno = 0;
    assert_int_eq(-1, gdSubmitCommandBuffer(cb, queue_id));
    assert_int_eq(EINVAL, errno);

    // Still ours
    assert_not_null(((struct gd_cmdbuf*)cb)->base_addr);
}

// Queues must skip the commands that they don't know and must detect commands with
// an invalid size.
void gd_cmdbuf_format_test(int argc, char *argv[])
{
    static const int queues[2] = {GD_GRAPHICS_QUEUE, GD_VBL_QUEUE};
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 62, 0);
    assert_not_null(pool);
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
    assert_not_null(cb);
    const int size = ((struct gd_cmdbuf*)cb)->size;

    // Rounded up to a multiple of 4
    assert_int_eq(64, size);

    for (int i = 0; i < 2; i++) {
        const int q = queues[i];

        // Unknown command, then end
        put_op(cb, 0, 0x7fff, 12);
        put_op(cb, 12, GD_OP_END, 4);
        assert_well_formed(pool, cb, q);

        // The command after an unknown one is looked at
        put_op(cb, 0, 0x7fff, 12);
        put_op(cb, 12, 0x7fff, 0);
        assert_malformed(cb, q);

        // Nothing is looked at after the end command
        put_op(cb, 0, GD_OP_END, 4);
        put_op(cb, 4, 0x7fff, 0);
        assert_well_formed(pool, cb, q);

        // Smaller than the header
        put_op(cb, 0, 0x7fff, 0);
        assert_malformed(cb, q);

        // Not a multiple of 4
        put_op(cb, 0, 0x7fff, 6);
        assert_malformed(cb, q);

        // Goes past the end of the buffer
        put_op(cb, 0, 0x7fff, size + 4);
        assert_malformed(cb, q);

        // Fills the whole buffer. The end command is missing
        put_op(cb, 0, 0x7fff, size);
        assert_well_formed(pool, cb, q);
    }

    // Known command that is too small. Only the VBL queue knows it
    put_op(cb, 0, GD_OP_SPRITE_MOVE, 4);
    put_op(cb, 4, GD_OP_END, 4);
    assert_malformed(cb, GD_VBL_QUEUE);
    assert_well_formed(pool, cb, GD_GRAPHICS_QUEUE);

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


static void assert_acquire_fails(int expected_err, gd_cmdpool_t _Nonnull pool, int flags)
{
    errno = 0;
    assert_null(gdAcquireCommandBuffer(pool, flags));
    assert_int_eq(expected_err, errno);
}

static void assert_create_pool_fails(gd_device_t _Nonnull dev, size_t capacity, size_t byteSize, int flags)
{
    errno = 0;
    assert_null(gdCreateCommandBufferPool(dev, capacity, byteSize, flags));
    assert_int_eq(EINVAL, errno);
}

// Acquires, releases and submits command buffers.
void gd_cmdpool_test(int argc, char *argv[])
{
    static const int flags[2] = {0, GD_POOL_PREALLOCATE};
    gd_cmdbuf_t cb[3];
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);

    assert_create_pool_fails(dev, 0, 64, 0);
    assert_create_pool_fails(dev, 65, 64, 0);
    assert_create_pool_fails(dev, 1, 0, 0);
    assert_create_pool_fails(dev, 1, 8*1024 + 1, 0);
    assert_create_pool_fails(dev, 1, 64, 0x1000);

    for (int i = 0; i < 2; i++) {
        gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 3, 64, flags[i]);
        assert_not_null(pool);

        // Use up the pool
        for (int j = 0; j < 3; j++) {
            cb[j] = gdAcquireCommandBuffer(pool, GD_NONBLOCK);
            assert_not_null(cb[j]);
            for (int k = 0; k < j; k++) {
                assert_true(cb[j] != cb[k]);
                assert_true(((struct gd_cmdbuf*)cb[j])->base_addr != ((struct gd_cmdbuf*)cb[k])->base_addr);
            }
        }
        assert_acquire_fails(EAGAIN, pool, GD_NONBLOCK);

        // A released buffer is available again. It can't be used anymore
        gdReleaseCommandBuffer(cb[1]);
        gdCmdBegin(cb[1]);
        gdCmdEnd(cb[1]);
        errno = 0;
        assert_int_eq(-1, gdSubmitCommandBuffer(cb[1], GD_VBL_QUEUE));
        assert_int_eq(EINVAL, errno);
        gdReleaseCommandBuffer(cb[1]);
        assert_ptr_eq(cb[1], gdAcquireCommandBuffer(pool, GD_NONBLOCK));
        assert_acquire_fails(EAGAIN, pool, GD_NONBLOCK);

        // A submitted buffer becomes available again
        for (int j = 0; j < 20; j++) {
            gdCmdBegin(cb[2]);
            gdCmdEnd(cb[2]);
            assert_ok(gdSubmitCommandBuffer(cb[2], (j & 1) ? GD_VBL_QUEUE : GD_GRAPHICS_QUEUE));
            cb[2] = gdAcquireCommandBuffer(pool, 0);
            assert_not_null(cb[2]);
        }

        // Unknown queue
        gdCmdBegin(cb[2]);
        gdCmdEnd(cb[2]);
        errno = 0;
        assert_int_eq(-1, gdSubmitCommandBuffer(cb[2], 1234));
        assert_int_eq(EINVAL, errno);

        // There are still acquired buffers
        gdDestroyCommandBufferPool(pool);
    }

    gdDestroyDevice(dev);
}


static void sleep_ms(int ms)
{
    nanotime_t delay;

    nanotime_from_ms(&delay, ms);
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
}

static void release_later(void* _Nullable arg)
{
    sleep_ms(250);
    gdReleaseCommandBuffer(arg);
}

// Waits for a command buffer that another vcpu releases.
void gd_cmdpool_wait_test(int argc, char *argv[])
{
    vcpu_attr_t attr;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 64, 0);
    assert_not_null(pool);
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
    assert_not_null(cb);

    vcpu_attr_init(&attr);
    vcpu_attr_setqos(&attr, VCPU_QOS_INTERACTIVE, VCPU_PRI_NORMAL);
    assert_not_null(vcpu_acquire(release_later, cb, &attr));
    vcpu_attr_destroy(&attr);

    assert_acquire_fails(EAGAIN, pool, GD_NONBLOCK);
    assert_ptr_eq(cb, gdAcquireCommandBuffer(pool, 0));

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}

// Waits forever. Press Ctrl-C to check that the wait can be interrupted. This also
// checks that the driver cleans up after us.
void gd_cmdpool_hang_test(int argc, char *argv[])
{
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 64, 0);
    assert_not_null(pool);
    assert_not_null(gdAcquireCommandBuffer(pool, 0));

    puts("Press Ctrl-C");
    (void)gdAcquireCommandBuffer(pool, 0);
    assert_true(false);
}


#define MAX_IMAGES  64

// The ids of destroyed images must not be reused right away, the number of images is
// limited and commands may refer to images that don't exist anymore.
void gd_image_id_test(int argc, char *argv[])
{
    static gd_image_t img[MAX_IMAGES];
    gd_image_info_t info;
    int n = 0;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_sprite_t spr = gdAcquireSprite(dev, -1);
    assert_not_null(spr);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 1, 256, 0);
    assert_not_null(pool);

    // Stale id
    gd_image_t img1 = gdCreateImage(dev, 16, 16, GD_RGB_SPRITE_2);
    assert_not_null(img1);
    struct gd_image stale = *(struct gd_image*)img1;
    gdDestroyImage(img1);
    gd_image_t img2 = gdCreateImage(dev, 16, 16, GD_RGB_SPRITE_2);
    assert_not_null(img2);
    assert_true(((struct gd_image*)img2)->img_d != stale.img_d);
    errno = 0;
    assert_int_eq(-1, gdGetImageInfo(&stale, &info));
    assert_int_eq(EINVAL, errno);
    assert_ok(gdGetImageInfo(img2, &info));

    // The same image several times, plus a stale one
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdShowSprite(cb, spr, false);
    gdCmdBindSpriteImage(cb, spr, img2);
    gdCmdBindSpriteImage(cb, spr, &stale);
    gdCmdBindSpriteImage(cb, spr, img2);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));

    // Destroy the image while it is bound to the sprite
    gdDestroyImage(img2);

    // Use up all images
    while (n < MAX_IMAGES) {
        errno = 0;
        img[n] = gdCreateImage(dev, 16, 1, GD_COLOR_INDEX1);
        if (img[n] == NULL) {
            break;
        }
        n++;
    }
    assert_int_eq(EMFILE, errno);
    assert_true(n > 0);
    while (n > 0) {
        gdDestroyImage(img[--n]);
    }

    img1 = gdCreateImage(dev, 16, 16, GD_COLOR_INDEX1);
    assert_not_null(img1);
    gdDestroyImage(img1);

    gdDestroyCommandBufferPool(pool);
    gdReleaseSprite(spr);
    gdDestroyDevice(dev);
}


// The colors that the VBL queue tests change. Used by the sprites 4 to 7. So the
// console isn't affected
#define TEST_CLR_IDX    24
#define TEST_CLR_COUNT  8

static void submit_colors(gd_cmdpool_t _Nonnull pool, size_t idx, size_t count, const gd_rgb32_t* _Nonnull clr)
{
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);

    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdClut(cb, idx, count, clr);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
}

static void assert_color(gd_device_t _Nonnull dev, size_t idx, gd_rgb32_t expected)
{
    gd_rgb32_t clr;

    assert_ok(gdGetClut(dev, idx, 1, &clr));
    assert_uint_eq(expected, clr & 0xf0f0f0);
}

// Asynchronous execution on the VBL queue: order, colors, waiting and draining.
void gd_vbl_queue_test(int argc, char *argv[])
{
    gd_rgb32_t old_clr[TEST_CLR_COUNT], clr[TEST_CLR_COUNT], last_clr;
    gd_clut_info_t info;
    nanotime_t t0, t1;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 8, 2048, 0);
    assert_not_null(pool);

    assert_ok(gdGetClut(dev, TEST_CLR_IDX, TEST_CLR_COUNT, old_clr));

    // Nothing to wait for
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    errno = 0;
    assert_int_eq(-1, gdWaitQueue(dev, 1234));
    assert_int_eq(EINVAL, errno);
    errno = 0;
    assert_int_eq(-1, gdDrainQueue(dev, 1234));
    assert_int_eq(EINVAL, errno);


    // Set colors
    for (int i = 0; i < TEST_CLR_COUNT; i++) {
        clr[i] = GD_RGB32_MAKE(i * 0x10, 0xf0 - i * 0x10, 0x50);
    }
    submit_colors(pool, TEST_CLR_IDX, TEST_CLR_COUNT, clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    for (int i = 0; i < TEST_CLR_COUNT; i++) {
        assert_color(dev, TEST_CLR_IDX + i, clr[i]);
    }

    // Skipped because not all of these colors exist
    assert_ok(gdGetClutInfo(dev, &info));
    assert_ok(gdGetClut(dev, info.entryCount - 1, 1, &last_clr));
    clr[0] = last_clr ^ 0xf0f0f0;
    submit_colors(pool, info.entryCount - 1, 2, clr);
    submit_colors(pool, info.entryCount, 1, clr);
    submit_colors(pool, 0xffff, 1, clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    assert_color(dev, info.entryCount - 1, last_clr & 0xf0f0f0);

    // Nothing to set
    submit_colors(pool, TEST_CLR_IDX, 0, clr);

    // Number of colors doesn't match the size of the command
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdClut(cb, TEST_CLR_IDX, 2, clr);
    gdCmdEnd(cb);
    ((gd_op_clut_rgb8_t*)((struct gd_cmdbuf*)cb)->base_addr)->count = 1000;
    assert_malformed(cb, GD_VBL_QUEUE);
    gdReleaseCommandBuffer(cb);


    // Executed in the order of submission
    for (int i = 0; i < 20; i++) {
        clr[0] = GD_RGB32_MAKE(0, (i & 0x0f) << 4, 0);
        submit_colors(pool, TEST_CLR_IDX, 1, clr);
    }
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    assert_color(dev, TEST_CLR_IDX, clr[0]);


    // More commands than what is executed in a single frame
    cb = gdAcquireCommandBuffer(pool, 0);
    assert_not_null(cb);
    gdCmdBegin(cb);
    for (int i = 0; i <= 150; i++) {
        clr[0] = GD_RGB32_MAKE((i & 0x0f) << 4, 0, 0);
        gdCmdClut(cb, TEST_CLR_IDX, 1, clr);
    }
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    assert_color(dev, TEST_CLR_IDX, clr[0]);


    // Waiting is synchronized with the display. The fastest display mode has 60 frames
    // per second
    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (int i = 0; i < 30; i++) {
        submit_colors(pool, TEST_CLR_IDX, 1, clr);
        assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    }
    assert_ok(clock_time(CLOCK_MONOTONIC, &t1));
    nanotime_sub(&t1, &t1, &t0);
    printf("30 frames: %ld ms\n", (long)nanotime_ms(&t1));
    assert_true(nanotime_ms(&t1) >= 450);
    assert_true(nanotime_ms(&t1) < 1500);


    // All command buffers are available again after draining
    for (int i = 0; i < 50; i++) {
        gd_cmdbuf_t cbs[8];

        for (int j = 0; j < 8; j++) {
            submit_colors(pool, TEST_CLR_IDX, 1, clr);
        }
        assert_ok(gdDrainQueue(dev, GD_VBL_QUEUE));
        for (int j = 0; j < 8; j++) {
            cbs[j] = gdAcquireCommandBuffer(pool, GD_NONBLOCK);
            assert_not_null(cbs[j]);
        }
        for (int j = 0; j < 8; j++) {
            gdReleaseCommandBuffer(cbs[j]);
        }
    }


    submit_colors(pool, TEST_CLR_IDX, TEST_CLR_COUNT, old_clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));

    // Destroy the pool while command buffers are waiting
    for (int i = 0; i < 8; i++) {
        submit_colors(pool, TEST_CLR_IDX, TEST_CLR_COUNT, old_clr);
    }
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


// Changes all colors that the console doesn't use and reads them back.
void gd_clut_test(int argc, char *argv[])
{
    static gd_rgb32_t old_clr[256], clr[256], cur_clr[256];
    gd_clut_info_t info;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 2048, 0);
    assert_not_null(pool);

    assert_ok(gdGetClutInfo(dev, &info));
    printf("%d colors, %d bits per component\n", (int)info.entryCount, (int)info.redBits);
    assert_true(info.entryCount == 32 || info.entryCount == 256);
    assert_true(info.redBits == 4 || info.redBits == 8);
    assert_int_eq((int)info.redBits, (int)info.greenBits);
    assert_int_eq((int)info.redBits, (int)info.blueBits);

    const gd_rgb32_t mask = (info.redBits == 8) ? 0xffffff : 0xf0f0f0;
    const size_t count = info.entryCount - TEST_CLR_IDX;

    assert_ok(gdGetClut(dev, TEST_CLR_IDX, count, old_clr));
    errno = 0;
    assert_int_eq(-1, gdGetClut(dev, TEST_CLR_IDX, count + 1, cur_clr));
    assert_int_eq(EINVAL, errno);

    // Every color has different upper and lower bits
    for (size_t i = 0; i < count; i++) {
        clr[i] = GD_RGB32_MAKE(i * 7 + 1, 255 - i, i * 29 + 3);
    }
    submit_colors(pool, TEST_CLR_IDX, count, clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    assert_ok(gdGetClut(dev, TEST_CLR_IDX, count, cur_clr));
    for (size_t i = 0; i < count; i++) {
        assert_uint_eq(clr[i] & mask, cur_clr[i] & 0xffffff);
    }

    // A few colors in the middle. Crosses a bank of 32 colors on AGA
    if (count > 16) {
        for (size_t i = 0; i < 16; i++) {
            clr[32 + i] = GD_RGB32_MAKE(i, i << 4, 0xa5);
        }
        submit_colors(pool, TEST_CLR_IDX + 32, 16, &clr[32]);
        assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
        assert_ok(gdGetClut(dev, TEST_CLR_IDX, count, cur_clr));
        for (size_t i = 0; i < count; i++) {
            assert_uint_eq(clr[i] & mask, cur_clr[i] & 0xffffff);
        }
    }

    submit_colors(pool, TEST_CLR_IDX, count, old_clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}

// What it should look like: the background slowly changes from black to blue, to white and
// then back to the original color. AGA: every frame has a new color and there are no
// visible steps. OCS and ECS: 16 steps for every color.
void gd_clut_fade_test(int argc, char *argv[])
{
    gd_rgb32_t old_clr;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 64, 0);
    assert_not_null(pool);

    assert_ok(gdGetClut(dev, 0, 1, &old_clr));
    for (int i = 0; i < 512; i++) {
        const int w = (i < 256) ? 0 : i - 256;
        const gd_rgb32_t clr = GD_RGB32_MAKE(w, w, (i < 256) ? i : 255);

        submit_colors(pool, 0, 1, &clr);
        assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    }
    submit_colors(pool, 0, 1, &old_clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


#define CS_BUFFERS  32
#define CS_CMDS     7

static long spin(long nloops)
{
    nanotime_t t0, t1;
    volatile long sum = 0;

    assert_ok(clock_time(CLOCK_MONOTONIC, &t0));
    for (long i = 0; i < nloops; i++) {
        sum += i;
    }
    assert_ok(clock_time(CLOCK_MONOTONIC, &t1));
    nanotime_sub(&t1, &t1, &t0);

    return (long)nanotime_ms(&t1);
}

// Measures how long the vertical blank interrupt handler needs to change all 256 colors.
// It does this once per frame while a loop is running. The loop takes longer then.
void gd_clut_speed_test(int argc, char *argv[])
{
    static gd_rgb32_t clr[256];
    gd_clut_info_t info;
    gd_display_mode_t mode;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);

    assert_ok(gdGetClutInfo(dev, &info));
    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &mode));
    if (info.entryCount < 256) {
        puts("needs 256 colors");
        gdDestroyDevice(dev);
        return;
    }

    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, CS_BUFFERS, 8192, 0);
    assert_not_null(pool);
    assert_ok(gdGetClut(dev, 0, 256, clr));

    // Number of loops that take about 2 seconds
    long nloops = 10000;
    long ms = spin(nloops);
    while (ms < 500) {
        nloops *= 2;
        ms = spin(nloops);
    }
    nloops = nloops / ms * 2000;
    const long idle_ms = spin(nloops);

    for (int i = 0; i < CS_BUFFERS; i++) {
        gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);

        assert_not_null(cb);
        gdCmdBegin(cb);
        for (int j = 0; j < CS_CMDS; j++) {
            gdCmdClut(cb, 0, 256, clr);
        }
        gdCmdEnd(cb);
        assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
    }
    const long busy_ms = spin(nloops);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));

    // The refresh rate of an interlaced mode counts both fields as one
    const long fields = busy_ms * ((mode.refreshRate < 40) ? 2 * mode.refreshRate : mode.refreshRate) / 1000;
    printf("loop: %ld ms, with color changes: %ld ms\n256 colors: %ld us\n", idle_ms, busy_ms, (busy_ms - idle_ms) * 1000 / fields);

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


#define VD_SPRITE_HEIGHT    16
#define VD_FRAMES           300

static void submit_sprite(gd_cmdpool_t _Nonnull pool, gd_sprite_t _Nonnull spr, gd_image_t _Nullable img)
{
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);

    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdBindSpriteImage(cb, spr, img);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
}

// Moves a sprite across the screen, and changes its image and its color in the same
// frame. The image is always destroyed right after the command buffer was submitted.
// What it should look like: a box that is red with a hole while it moves to the right and
// green without a hole while it moves to the left. It never flickers and never has the
// wrong color.
void gd_vbl_sprite_test(int argc, char *argv[])
{
    static uint16_t box[2][VD_SPRITE_HEIGHT];
    static const uint16_t blank[VD_SPRITE_HEIGHT];
    static const gd_rgb32_t colors[2] = {GD_RGB32_MAKE(0xf0, 0, 0), GD_RGB32_MAKE(0, 0xf0, 0)};
    gd_rgb32_t old_clr;
    gd_display_mode_t mode;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_sprite_t spr = gdAcquireSprite(dev, 5);
    assert_not_null(spr);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 128, GD_POOL_PREALLOCATE);
    assert_not_null(pool);

    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &mode));
    for (int i = 0; i < VD_SPRITE_HEIGHT; i++) {
        box[0][i] = (i >= 4 && i < VD_SPRITE_HEIGHT - 4) ? 0xf00f : 0xffff;
        box[1][i] = 0xffff;
    }

    // Color 1 of the sprites 4 and 5
    assert_ok(gdGetClut(dev, 25, 1, &old_clr));

    const int max_x = mode.width - 32;
    const int step = max_x / 50;
    int x = 0, dx = step;
    for (int i = 0; i < VD_FRAMES; i++) {
        const int which = (dx > 0) ? 0 : 1;
        const void* planes[2];
        planes[0] = box[which];
        planes[1] = blank;

        gd_image_t img = gdCreateImage(dev, 16, VD_SPRITE_HEIGHT, GD_RGB_SPRITE_2);
        assert_not_null(img);
        assert_ok(gdWritePixels(img, planes, 2, GD_COLOR_INDEX2));

        gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
        assert_not_null(cb);
        gdCmdBegin(cb);
        gdCmdMoveSprite(cb, spr, x, mode.height / 2);
        gdCmdBindSpriteImage(cb, spr, img);
        gdCmdClut(cb, 25, 1, &colors[which]);
        gdCmdEnd(cb);
        assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
        gdDestroyImage(img);
        assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));

        x += dx;
        if (x < 0 || x > max_x) {
            dx = -dx;
            x += dx;
        }
    }

    // Images that can't be bound to a sprite are skipped
    gd_image_t img = gdCreateImage(dev, 16, 512, GD_RGB_SPRITE_2);
    assert_not_null(img);
    submit_sprite(pool, spr, img);
    gdDestroyImage(img);
    img = gdCreateImage(dev, 16, 16, GD_COLOR_INDEX2);
    assert_not_null(img);
    submit_sprite(pool, spr, img);
    gdDestroyImage(img);

    // Remove the image
    submit_sprite(pool, spr, NULL);

    gd_cmdbuf_t cb = gdAcquireCommandBuffer(pool, 0);
    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdClut(cb, 25, 1, &old_clr);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));

    gdReleaseSprite(spr);
    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}

// Terminates without cleaning up: the queue is full, a sprite is visible and an image is
// mapped. The driver has to clean up. Nothing may be left on the screen.
void gd_exit_test(int argc, char *argv[])
{
    gd_image_data_t data;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_sprite_t spr = gdAcquireSprite(dev, 5);
    assert_not_null(spr);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 20, 128, 0);
    assert_not_null(pool);

    gd_image_t img = gdCreateImage(dev, 16, 100, GD_RGB_SPRITE_2);
    assert_not_null(img);
    assert_ok(gdMapImage(img, GD_MAP_RW, &data));
    for (int y = 0; y < 100; y++) {
        *(uint16_t*)((char*)data.plane[0] + y * data.bytesPerRow) = 0xffff;
        *(uint16_t*)((char*)data.plane[1] + y * data.bytesPerRow) = 0xffff;
    }

    submit_sprite(pool, spr, img);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    sleep_ms(500);

    for (int i = 0; i < 19; i++) {
        submit_sprite(pool, spr, (i & 1) ? NULL : img);
    }
    exit(0);
}


#define MODE_MAX_RECTS      64
#define MAX_SKIPPED_MODES   50  // PAL or NTSC on AGA: 45 modes

static void fill_rect(gd_cmdpool_t _Nonnull pool, gd_cmdbuf_t* _Nonnull pcb, int* _Nonnull pcount, gd_image_t _Nonnull fb, int x, int y, int w, int h, int color)
{
    if (*pcount == MODE_MAX_RECTS) {
        gdCmdEnd(*pcb);
        assert_ok(gdSubmitCommandBuffer(*pcb, GD_GRAPHICS_QUEUE));
        *pcb = NULL;
        *pcount = 0;
    }
    if (*pcb == NULL) {
        *pcb = gdAcquireCommandBuffer(pool, 0);
        assert_not_null(*pcb);
        gdCmdBegin(*pcb);
    }
    gdCmdFillRect(*pcb, fb, x, y, w, h, color);
    (*pcount)++;
}

// Asks the console to switch to the display mode and waits until this has happened. Returns
// false if the display mode doesn't change. 'cur' is the current display mode.
static bool try_switch_mode(gd_device_t _Nonnull dev, const gd_display_mode_t* _Nonnull mode, gd_display_mode_t* _Nonnull cur)
{
    printf("\033[=%d;%d;%dz\033[?25l", mode->width, mode->height, mode->pixelFormat);
    fflush(stdout);

    for (int i = 0; i < 100; i++) {
        assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, cur));
        if (cur->width == mode->width && cur->height == mode->height && cur->pixelFormat == mode->pixelFormat) {
            // The console still has to map and to clear the screen
            sleep_ms(200);
            return true;
        }
        sleep_ms(20);
    }
    return false;
}

static void switch_mode(gd_device_t _Nonnull dev, const gd_display_mode_t* _Nonnull mode)
{
    gd_display_mode_t cur;

    if (try_switch_mode(dev, mode, &cur)) {
        return;
    }
    printf("\033[?25h%d x %d, format %d\n", mode->width, mode->height, mode->pixelFormat);
    // The display mode isn't available or this isn't the console
    assert_int_eq(mode->width, cur.width);
    assert_int_eq(mode->height, cur.height);
    assert_int_eq(mode->pixelFormat, cur.pixelFormat);
}

// Draws the test picture of a display mode
static void draw_mode(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool, const gd_display_mode_t* _Nonnull mode)
{
    static gd_rgb32_t clr[256];
    gd_clut_info_t info;
    gd_cmdbuf_t cb = NULL;
    int count = 0;
    const int w = mode->width;
    const int h = mode->height;
    const int format = mode->pixelFormat;
    const bool is_ham = (format == GD_RGB_HAM_6 || format == GD_RGB_HAM_8);
    gd_image_t fb = gdCreateFrontBufferImage(dev);
    assert_not_null(fb);

    // Colors: from dark blue to yellow. HAM: only black and white
    int ncolors = (format == GD_RGB_EHB_6) ? 32 : 1 << format;
    if (is_ham) {
        ncolors = 32;
    }
    assert_ok(gdGetClutInfo(dev, &info));
    assert_true(ncolors <= (int)info.entryCount);
    for (int i = 0; i < ncolors; i++) {
        const int c = i * 255 / (ncolors - 1);

        clr[i] = GD_RGB32_MAKE(c, c, 128 - c / 2);
    }
    if (is_ham) {
        for (int i = 0; i < ncolors; i++) {
            clr[i] = (i == 0) ? GD_RGB32_MAKE(0, 0, 0) : GD_RGB32_MAKE(255, 255, 255);
        }
    }
    submit_colors(pool, 0, ncolors, clr);

    // A frame that touches all 4 edges of the screen, and black inside
    const int frame = (is_ham) ? ((format == GD_RGB_HAM_8) ? 1 << 2 : 1) : ncolors - 1;
    fill_rect(pool, &cb, &count, fb, 0, 0, w, h, frame);
    fill_rect(pool, &cb, &count, fb, 1, 1, w - 2, h - 2, 0);

    if (is_ham) {
        // From top to bottom: ramps for red, green and blue
        static const int ctrl[3] = {2, 3, 1};
        const int nvalues = (format == GD_RGB_HAM_8) ? 64 : 16;

        for (int band = 0; band < 3; band++) {
            for (int i = 0; i < nvalues; i++) {
                const int x0 = 16 + i * (w - 32) / nvalues;
                const int x1 = 16 + (i + 1) * (w - 32) / nvalues;
                const int color = (format == GD_RGB_HAM_8) ? (i << 2) | ctrl[band] : (ctrl[band] << 4) | i;

                fill_rect(pool, &cb, &count, fb, x0, 16 + band * (h - 32) / 3, x1 - x0, (h - 32) / 3 - 4, color);
            }
        }
    }
    else {
        // A bar for every color. EHB: the lower half has the same colors with half of the
        // brightness
        for (int i = 0; i < ncolors; i++) {
            const int x0 = 16 + i * (w - 32) / ncolors;
            const int x1 = 16 + (i + 1) * (w - 32) / ncolors;

            if (format == GD_RGB_EHB_6) {
                fill_rect(pool, &cb, &count, fb, x0, 16, x1 - x0, (h - 32) / 2, i);
                fill_rect(pool, &cb, &count, fb, x0, 16 + (h - 32) / 2, x1 - x0, (h - 32) / 2, 32 + i);
            }
            else {
                fill_rect(pool, &cb, &count, fb, x0, 16, x1 - x0, h - 32, i);
            }
        }
    }

    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE));
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    gdDestroyImage(fb);
}

// Shows a picture in every display mode of the machine, for 2 seconds each. What it should
// look like:
// - a thin frame that is complete on all 4 sides
// - INDEXn: bars from dark blue to yellow. 8 bars with 3 planes, a smooth gradient with 8
// - EHB: same with 32 bars. The lower half is darker
// - HAM: red, green and blue ramps from black. 16 steps with HAM6, smooth with HAM8
// The old and the new framebuffer exist at the same time during a switch: up to 1.3 MB with
// 1280 x 512 pixels. Modes that don't fit into memory are skipped and listed at the end.
// Needs to run on the console because it uses a control sequence of the console.
void gd_modes_test(int argc, char *argv[])
{
    static gd_rgb32_t old_clr[256];
    gd_display_mode_t old_mode, mode, cur;
    gd_display_mode_t skipped[MAX_SKIPPED_MODES];
    gd_clut_info_t info;
    int n = 0, nskipped = 0;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 4096, GD_POOL_PREALLOCATE);
    assert_not_null(pool);

    assert_ok(gdGetClutInfo(dev, &info));
    assert_ok(gdGetClut(dev, 0, info.entryCount, old_clr));
    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &old_mode));
    const bool is_pal = (old_mode.height == 256 || old_mode.height == 512);

    for (int i = 0; gdEnumDisplayModes(dev, i, &mode); i++) {
        if (is_pal == (mode.height == 256 || mode.height == 512)) {
            if (try_switch_mode(dev, &mode, &cur)) {
                draw_mode(dev, pool, &mode);
                sleep_ms(2000);
                n++;
            }
            else {
                assert_true(nskipped < MAX_SKIPPED_MODES);
                skipped[nskipped++] = mode;
            }
        }
    }

    // Restore the colors first because the console only sets the ones that it uses
    submit_colors(pool, 0, info.entryCount, old_clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    switch_mode(dev, &old_mode);
    printf("\033[?25h%d modes\n", n);
    for (int i = 0; i < nskipped; i++) {
        printf("skipped: %d x %d, format %d\n", skipped[i].width, skipped[i].height, skipped[i].pixelFormat);
    }
    assert_true(n > 0);

    gdDestroyCommandBufferPool(pool);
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
        {GD_RGB_HAM_8, GD_RGB_HAM_8, 8},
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


#define SI_HEIGHT   5

// Creates sprite images of different widths and checks the layout of the pixels. Images that
// are too wide must be rejected. The pixels to the right of an image must be 0.
void gd_sprite_image_test(int argc, char *argv[])
{
    static const int widths[] = {1, 8, 16, 17, 32, 33, 64, 65, 0};
    static unsigned char src[2][SI_HEIGHT * 8];
    const void* planes[2] = {src[0], src[1]};
    gd_sprite_constraints_t cons;
    gd_clut_info_t info;
    gd_image_data_t data;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);

    // Only AGA has more than 32 colors
    assert_ok(gdGetClutInfo(dev, &info));
    assert_ok(gdGetSpriteConstraints(dev, &cons));
    assert_int_eq(1, cons.minWidth);
    assert_int_eq((info.entryCount > 32) ? 64 : 16, cons.maxWidth);

    for (int i = 0; i < SI_HEIGHT * 8; i++) {
        src[0][i] = (unsigned char)(i + 1);
        src[1][i] = (unsigned char)(i + 101);
    }

    for (int i = 0; widths[i] > 0; i++) {
        const int nbytes = (widths[i] + 7) / 8;

        errno = 0;
        gd_image_t img = gdCreateImage(dev, widths[i], SI_HEIGHT, GD_RGB_SPRITE_2);
        if (widths[i] > cons.maxWidth) {
            assert_null(img);
            assert_int_eq(EINVAL, errno);
            continue;
        }
        assert_not_null(img);
        assert_ok(gdWritePixels(img, planes, 8, GD_COLOR_INDEX2));

        assert_ok(gdMapImage(img, GD_MAP_RDONLY, &data));
        assert_ulong_eq(2, data.planeCount);
        assert_ulong_eq(2 * cons.maxWidth / 8, data.bytesPerRow);
        for (int p = 0; p < 2; p++) {
            for (int y = 0; y < SI_HEIGHT; y++) {
                const unsigned char* sp = &src[p][y * 8];
                const unsigned char* dp = (const unsigned char*)data.plane[p] + y * data.bytesPerRow;

                for (int x = 0; x < cons.maxWidth / 8; x++) {
                    assert_uint_eq((x < nbytes) ? sp[x] : 0, dp[x]);
                }
            }
        }
        assert_ok(gdUnmapImage(img));
        gdDestroyImage(img);
    }

    gdDestroyDevice(dev);
}


#define SW_COUNT    6
#define SW_HEIGHT   32

static void set_sprite_pixel(unsigned char planes[2][SW_HEIGHT * 8], int x, int y, int color)
{
    const int i = y * 8 + (x >> 3);
    const unsigned char bit = 0x80 >> (x & 7);

    for (int p = 0; p < 2; p++) {
        if (color & (1 << p)) {
            planes[p][i] |= bit;
        }
        else {
            planes[p][i] &= ~bit;
        }
    }
}

// Shows 6 sprites next to each other, and a white bar with the same position and width below
// every one of them
static void draw_sprites(gd_device_t _Nonnull dev, gd_cmdpool_t _Nonnull pool)
{
    static const int ids[SW_COUNT] = {1, 3, 4, 5, 6, 7};
    static const int widths[SW_COUNT] = {1, 16, 33, 64, 48, 64};
    static unsigned char pix[2][SW_HEIGHT * 8];
    const void* planes[2] = {pix[0], pix[1]};
    static const gd_rgb32_t clr[8] = {
        GD_RGB32_MAKE(0, 0, 0), GD_RGB32_MAKE(255, 255, 0), GD_RGB32_MAKE(0, 0, 255), GD_RGB32_MAKE(255, 255, 255),
        GD_RGB32_MAKE(0, 0, 0), GD_RGB32_MAKE(255, 255, 0), GD_RGB32_MAKE(255, 0, 0), GD_RGB32_MAKE(255, 255, 255)
    };
    gd_sprite_t spr[SW_COUNT];
    gd_sprite_constraints_t cons;
    gd_display_mode_t mode;
    gd_cmdbuf_t cb = NULL;
    int count = 0;
    int x = 16;

    assert_ok(gdGetSpriteConstraints(dev, &cons));
    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &mode));
    const int y = mode.height / 2;
    gd_image_t fb = gdCreateFrontBufferImage(dev);
    assert_not_null(fb);

    submit_colors(pool, TEST_CLR_IDX, TEST_CLR_COUNT, clr);

    for (int i = 0; i < SW_COUNT; i++) {
        const int w = (widths[i] < cons.maxWidth) ? widths[i] : cons.maxWidth;

        // A frame, and a diagonal from the top left to the bottom right corner
        memset(pix, 0, sizeof(pix));
        for (int py = 0; py < SW_HEIGHT; py++) {
            for (int px = 0; px < w; px++) {
                const bool is_frame = (px == 0 || px == w - 1 || py == 0 || py == SW_HEIGHT - 1);

                set_sprite_pixel(pix, px, py, (is_frame) ? 1 : ((px * SW_HEIGHT / w == py) ? 3 : 2));
            }
        }

        spr[i] = gdAcquireSprite(dev, ids[i]);
        assert_not_null(spr[i]);
        gd_image_t img = gdCreateImage(dev, w, SW_HEIGHT, GD_RGB_SPRITE_2);
        assert_not_null(img);
        assert_ok(gdWritePixels(img, planes, 8, GD_COLOR_INDEX2));

        gd_cmdbuf_t vb = gdAcquireCommandBuffer(pool, 0);
        assert_not_null(vb);
        gdCmdBegin(vb);
        gdCmdBindSpriteImage(vb, spr[i], img);
        gdCmdMoveSprite(vb, spr[i], x << cons.xShift, y);
        gdCmdEnd(vb);
        assert_ok(gdSubmitCommandBuffer(vb, GD_VBL_QUEUE));
        gdDestroyImage(img);

        fill_rect(pool, &cb, &count, fb, x << cons.xShift, y + ((SW_HEIGHT + 2) << cons.yShift), w << cons.xShift, 4, 7);
        x += w + 8;
    }

    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE));
    assert_ok(gdWaitQueue(dev, GD_GRAPHICS_QUEUE));
    sleep_ms(5000);

    gdReleaseSprites(spr, SW_COUNT);
    gdDestroyImage(fb);
}

// Shows the 6 sprites that are not used by the console, for 5 seconds per display mode: first
// in the current one and then in the one that needs the most DMA cycles (640 pixels and 8
// planes on AGA). All 8 sprites are on the screen together with the pointer and the cursor.
// What it should look like: 6 boxes with a frame that is complete on all 4 sides, and a
// diagonal line without jumps from the top left to the bottom right corner. Widths: 1, 16,
// 33, 64, 48, 64 sprite pixels (1 and 16 on OCS/ECS). A sprite pixel is as wide as a display
// pixel on AGA, and as wide as a 320 pixel on OCS/ECS. The white bars below the boxes start and end
// at the same positions as the boxes. The colors of the first two boxes are those of the
// pointer and the cursor, which means that the diagonal is hard to see.
// Needs to run on the console because it uses a control sequence of the console.
void gd_sprite_wide_test(int argc, char *argv[])
{
    gd_rgb32_t old_clr[TEST_CLR_COUNT];
    gd_display_mode_t old_mode, mode, best;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    gd_cmdpool_t pool = gdCreateCommandBufferPool(dev, 2, 4096, GD_POOL_PREALLOCATE);
    assert_not_null(pool);

    assert_ok(gdGetDisplayInfo(dev, GD_DISPLAY_MODE, &old_mode));
    assert_ok(gdGetClut(dev, TEST_CLR_IDX, TEST_CLR_COUNT, old_clr));

    best = old_mode;
    for (int i = 0; gdEnumDisplayModes(dev, i, &mode); i++) {
        if (mode.width == old_mode.width && mode.height == old_mode.height
            && mode.pixelFormat <= GD_COLOR_INDEX8 && mode.pixelFormat > best.pixelFormat) {
            best = mode;
        }
    }

    printf("\033[2J");
    fflush(stdout);
    sleep_ms(200);
    draw_sprites(dev, pool);

    switch_mode(dev, &best);
    printf("\033[?25h");
    fflush(stdout);
    sleep_ms(200);
    draw_sprites(dev, pool);

    submit_colors(pool, TEST_CLR_IDX, TEST_CLR_COUNT, old_clr);
    assert_ok(gdWaitQueue(dev, GD_VBL_QUEUE));
    switch_mode(dev, &old_mode);
    printf("\033[?25h");

    gdDestroyCommandBufferPool(pool);
    gdDestroyDevice(dev);
}


// Enumerates all display modes. The end of the list must be reported with
// errno == 0.
void gd_enum_modes_test(int argc, char *argv[])
{
    gd_display_mode_t mode;
    gd_clut_info_t info;
    gd_device_t dev = gdCreateMainDevice();
    assert_not_null(dev);
    int i = 0;
    int has_ham8 = 0;

    errno = 0;
    while (gdEnumDisplayModes(dev, i, &mode) && i < 1000) {
        // Every mode in the list is available
        assert_ok(gdDisplayMode(dev, &mode, NULL, GD_CHECK));
        if (mode.pixelFormat == GD_RGB_HAM_8) {
            has_ham8 = 1;
        }
        i++;
    }
    assert_int_eq(0, errno);
    printf("%d modes\n", i);

    // AGA: 10 sizes with 9 formats. OCS and ECS: 5 formats with 320 pixels, 2 with 640
    assert_ok(gdGetClutInfo(dev, &info));
    assert_int_eq((info.entryCount == 256) ? 90 : 18, i);
    assert_bool_eq(info.entryCount == 256, has_ham8 != 0);

    // Modes that don't exist
    assert_true(gdEnumDisplayModes(dev, 0, &mode));
    mode.pixelFormat = GD_RGB_SPRITE_2;
    errno = 0;
    assert_int_eq(-1, gdDisplayMode(dev, &mode, NULL, GD_CHECK));
    assert_int_eq(ENOTSUP, errno);
    mode.pixelFormat = 1000;
    assert_int_eq(-1, gdDisplayMode(dev, &mode, NULL, GD_CHECK));
    mode.pixelFormat = -1;
    assert_int_eq(-1, gdDisplayMode(dev, &mode, NULL, GD_CHECK));
    mode.pixelFormat = GD_COLOR_INDEX3;
    mode.width++;
    assert_int_eq(-1, gdDisplayMode(dev, &mode, NULL, GD_CHECK));

    gdDestroyDevice(dev);
}


// The collisions that the collision test looks at. The sprites of the pointer and the cursor
// are not part of it
#define CT_ODD_45   GD_COLLISION_ODD_PLANES_SPRITE_45
#define CT_ODD_67   GD_COLLISION_ODD_PLANES_SPRITE_67
#define CT_EVEN_45  GD_COLLISION_EVEN_PLANES_SPRITE_45
#define CT_EVEN_67  GD_COLLISION_EVEN_PLANES_SPRITE_67
#define CT_45_67    GD_COLLISION_SPRITE_45_67
#define CT_MASK     (CT_ODD_45 | CT_ODD_67 | CT_EVEN_45 | CT_EVEN_67 | CT_45_67)

// Where a sprite is
#define CT_AWAY     0       // on color 0. Every sprite has its own place
#define CT_BOX      1       // on the box. Sprites on the box touch each other
#define CT_TOUCH    2       // touches the sprite 4 if that one is away

typedef struct collision_case {
    int                 color;      // color of the box
    int                 pos[3];     // sprites 4, 5 and 6
    gd_collision_mode_t mode;
    unsigned int        expected;
} collision_case_t;

typedef struct collision_test {
    gd_device_t     dev;
    gd_cmdpool_t    pool;
    gd_sprite_t     spr[3];
    gd_image_t      img[3];
} collision_test_t;

static void submit_collision_case(collision_test_t* _Nonnull self, const collision_case_t* _Nonnull cp)
{
    static const int away_x[3] = {40, 220, 100};
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(self->pool, 0);

    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdSetCollisionMode(cb, &cp->mode);
    for (int i = 0; i < 3; i++) {
        switch (cp->pos[i]) {
            case CT_BOX:    gdCmdMoveSprite(cb, self->spr[i], 150 + i * 5, 110); break;
            case CT_TOUCH:  gdCmdMoveSprite(cb, self->spr[i], 46, 106); break;
            default:        gdCmdMoveSprite(cb, self->spr[i], away_x[i], 100); break;
        }
    }
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
    assert_ok(gdWaitQueue(self->dev, GD_VBL_QUEUE));
}

static void check_collision(collision_test_t* _Nonnull self, int num, const collision_case_t* _Nonnull cp)
{
    unsigned int collisions;
    gd_image_t fb = gdCreateFrontBufferImage(self->dev);
    assert_not_null(fb);
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(self->pool, 0);

    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdFillRect(cb, fb, 140, 90, 64, 60, cp->color);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_GRAPHICS_QUEUE));
    assert_ok(gdWaitQueue(self->dev, GD_GRAPHICS_QUEUE));
    gdDestroyImage(fb);

    // The frame in which the change happens is not complete. Interlaced frames are slow
    submit_collision_case(self, cp);
    sleep_ms(100);
    assert_ok(gdGetSpriteCollisions(self->dev, &collisions));
    sleep_ms(100);
    assert_ok(gdGetSpriteCollisions(self->dev, &collisions));

    if ((collisions & CT_MASK) != cp->expected) {
        printf("\033[H\033[?25hcase %d: $%x, expected $%x\n", num, collisions & CT_MASK, cp->expected);
        assert_true(false);
    }
}

// Lets sprites touch each other and boxes with different colors. Takes a few seconds.
// Needs to run on the console because it uses a control sequence of the console.
void gd_collision_test(int argc, char *argv[])
{
    static const collision_case_t cases[] = {
        // Sprites only
        {0, {CT_AWAY, CT_AWAY, CT_AWAY}, {0, 0, 0}, 0},
        {0, {CT_AWAY, CT_AWAY, CT_TOUCH}, {0, 0, 0}, CT_45_67},
        {7, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0, 0}, 0},
        // Sprite 5 touches sprite 6 on the box. It only counts if this is turned on
        {0, {CT_AWAY, CT_BOX, CT_BOX}, {0, 0, 0}, 0},
        {0, {CT_AWAY, CT_BOX, CT_BOX}, {1 << 5, 0, 0}, CT_45_67},
        {0, {CT_AWAY, CT_BOX, CT_BOX}, {(1 << 1) | (1 << 3) | (1 << 7), 0, 0}, 0},
        // Odd planes
        {1, {CT_AWAY, CT_AWAY, CT_AWAY}, {0, 0x01, 0x01}, 0},
        {1, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x01, 0x01}, CT_ODD_45},
        {1, {CT_AWAY, CT_AWAY, CT_BOX}, {0, 0x01, 0x01}, CT_ODD_67},
        {2, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x01, 0x01}, 0},
        {1, {CT_AWAY, CT_BOX, CT_AWAY}, {0, 0x01, 0x01}, 0},
        {1, {CT_AWAY, CT_BOX, CT_AWAY}, {1 << 5, 0x01, 0x01}, CT_ODD_45},
        // All odd planes have to match
        {4, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x05, 0x04}, CT_ODD_45},
        {5, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x05, 0x04}, 0},
        {5, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x05, 0x05}, CT_ODD_45},
        // Color 0 counts too
        {1, {CT_AWAY, CT_AWAY, CT_BOX}, {0, 0x01, 0x00}, CT_ODD_45},
        // Even planes
        {2, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x02, 0x02}, CT_EVEN_45},
        {1, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x02, 0x02}, 0},
        {2, {CT_AWAY, CT_AWAY, CT_BOX}, {0, 0x02, 0x02}, CT_EVEN_67},
        // Everything together
        {3, {CT_BOX, CT_AWAY, CT_BOX}, {0, 0x03, 0x03}, CT_MASK}
    };
    // The planes 7 and 8 have their own register
    static const collision_case_t aga_cases[] = {
        {0x40, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x40, 0x40}, CT_ODD_45},
        {0x80, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x40, 0x40}, 0},
        {0x80, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x80, 0x80}, CT_EVEN_45},
        {0x40, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x80, 0x80}, 0},
        {0xc0, {CT_AWAY, CT_AWAY, CT_BOX}, {0, 0xc0, 0xc0}, CT_ODD_67 | CT_EVEN_67},
        {0x01, {CT_BOX, CT_AWAY, CT_AWAY}, {0, 0x01, 0x01}, CT_ODD_45}
    };
    static uint16_t pix[16];
    const void* planes[2] = {pix, pix};
    collision_test_t ct;
    gd_display_mode_t old_mode, mode, cur;
    gd_clut_info_t info;
    unsigned int collisions;

    ct.dev = gdCreateMainDevice();
    assert_not_null(ct.dev);
    ct.pool = gdCreateCommandBufferPool(ct.dev, 2, 512, 0);
    assert_not_null(ct.pool);

    // No sprites: the mode isn't changed and there are no collisions
    gd_cmdbuf_t cb = gdAcquireCommandBuffer(ct.pool, 0);
    assert_not_null(cb);
    gdCmdBegin(cb);
    gdCmdSetCollisionMode(cb, &cases[0].mode);
    gdCmdEnd(cb);
    assert_ok(gdSubmitCommandBuffer(cb, GD_VBL_QUEUE));
    assert_ok(gdWaitQueue(ct.dev, GD_VBL_QUEUE));
    collisions = 1;
    assert_ok(gdGetSpriteCollisions(ct.dev, &collisions));
    assert_uint_eq(0, collisions);


    printf("\033[2J\033[?25l");
    fflush(stdout);
    sleep_ms(200);

    memset(pix, 0xff, sizeof(pix));
    for (int i = 0; i < 3; i++) {
        ct.spr[i] = gdAcquireSprite(ct.dev, 4 + i);
        assert_not_null(ct.spr[i]);
        ct.img[i] = gdCreateImage(ct.dev, 16, 16, GD_RGB_SPRITE_2);
        assert_not_null(ct.img[i]);
        assert_ok(gdWritePixels(ct.img[i], planes, 2, GD_COLOR_INDEX2));
        submit_sprite(ct.pool, ct.spr[i], ct.img[i]);
        assert_ok(gdWaitQueue(ct.dev, GD_VBL_QUEUE));
    }


    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        check_collision(&ct, (int)i, &cases[i]);
    }


    // The sprites touch each other for a single frame. We don't miss this, no matter how late
    // we ask. It is reported once
    submit_collision_case(&ct, &cases[0]);
    sleep_ms(100);
    assert_ok(gdGetSpriteCollisions(ct.dev, &collisions));
    submit_collision_case(&ct, &cases[1]);
    submit_collision_case(&ct, &cases[0]);
    sleep_ms(500);
    assert_ok(gdGetSpriteCollisions(ct.dev, &collisions));
    assert_uint_eq(CT_45_67, collisions & CT_MASK);
    assert_ok(gdGetSpriteCollisions(ct.dev, &collisions));
    assert_uint_eq(0, collisions & CT_MASK);


    // AGA: 8 planes
    assert_ok(gdGetClutInfo(ct.dev, &info));
    if (info.entryCount == 256) {
        assert_ok(gdGetDisplayInfo(ct.dev, GD_DISPLAY_MODE, &old_mode));
        mode = old_mode;
        mode.pixelFormat = GD_COLOR_INDEX8;

        const bool has_switched = try_switch_mode(ct.dev, &mode, &cur);
        if (has_switched) {
            for (size_t i = 0; i < sizeof(aga_cases) / sizeof(aga_cases[0]); i++) {
                check_collision(&ct, 100 + (int)i, &aga_cases[i]);
            }
        }
        switch_mode(ct.dev, &old_mode);
        if (!has_switched) {
            printf("Not enough memory for 8 planes\n");
        }
    }


    // No collisions anymore without sprites
    submit_collision_case(&ct, &cases[1]);
    sleep_ms(100);
    gdReleaseSprites(ct.spr, 3);
    assert_ok(gdGetSpriteCollisions(ct.dev, &collisions));
    assert_uint_eq(0, collisions);

    for (int i = 0; i < 3; i++) {
        gdDestroyImage(ct.img[i]);
    }
    gdDestroyCommandBufferPool(ct.pool);
    gdDestroyDevice(ct.dev);
    printf("\033[?25h");
}
