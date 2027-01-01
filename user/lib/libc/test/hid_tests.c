// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ext/nanotime.h>
#include <kpi/gd_core.h>
#include <serena/clock.h>
#include <serena/fd.h>
#include <serena/file.h>
#include <serena/hid.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"

// An arrow with 16 x 16 pixels. 'o' is the frame (color 1) and '#' is the interior (color 3).
static const uint16_t gArrow_Plane0[] = {
    0xc000,     // oo..............
    0xe000,     // o#o.............
    0xf000,     // o##o............
    0xf800,     // o###o...........
    0xfc00,     // o####o..........
    0xfe00,     // o#####o.........
    0xff00,     // o######o........
    0xff80,     // o#######o.......
    0xffc0,     // o########o......
    0xffe0,     // o#####ooooo.....
    0xfe00,     // o##o##o.........
    0xef00,     // o#o.o##o........
    0xcf00,     // oo..o##o........
    0x8780,     // o....o##o.......
    0x0780,     // .....o##o.......
    0x0380,     // ......ooo.......
};

static const uint16_t gArrow_Plane1[] = {
    0x0000,     // oo..............
    0x4000,     // o#o.............
    0x6000,     // o##o............
    0x7000,     // o###o...........
    0x7800,     // o####o..........
    0x7c00,     // o#####o.........
    0x7e00,     // o######o........
    0x7f00,     // o#######o.......
    0x7f80,     // o########o......
    0x7c00,     // o#####ooooo.....
    0x6c00,     // o##o##o.........
    0x4600,     // o#o.o##o........
    0x0600,     // oo..o##o........
    0x0300,     // o....o##o.......
    0x0300,     // .....o##o.......
    0x0000,     // ......ooo.......
};

static const uint16_t* gArrow_Planes[2] = {
    gArrow_Plane0,
    gArrow_Plane1
};

static const int gArrow_Width = 16;
static const int gArrow_Height = 16;


// The same arrow for displays with 640 pixels per line, where a pixel is only half as wide.
// 32 x 16 pixels.
static const uint32_t gHiresArrow_Plane0[] = {
    0xc0000000,     // oo......................
    0xf0000000,     // oooo....................
    0xfc000000,     // oo##oo..................
    0xff000000,     // oo####oo................
    0xffc00000,     // oo######oo..............
    0xfff80000,     // oo########ooo...........
    0xfffe0000,     // oo###########oo.........
    0xffff8000,     // oo#############oo.......
    0xffffe000,     // oo###############oo.....
    0xfffff800,     // oo###########oooooooo...
    0xfff80000,     // oo###oo####oo...........
    0xf9fc0000,     // oo#oo..oo###oo..........
    0xe0fe0000,     // ooo.....oo###oo.........
    0x807f0000,     // o........oo###oo........
    0x003f8000,     // ..........oo###oo.......
    0x001e0000,     // ...........oooo.........
};

static const uint32_t gHiresArrow_Plane1[] = {
    0x00000000,     // oo......................
    0x00000000,     // oooo....................
    0x30000000,     // oo##oo..................
    0x3c000000,     // oo####oo................
    0x3f000000,     // oo######oo..............
    0x3fc00000,     // oo########ooo...........
    0x3ff80000,     // oo###########oo.........
    0x3ffe0000,     // oo#############oo.......
    0x3fff8000,     // oo###############oo.....
    0x3ff80000,     // oo###########oooooooo...
    0x39e00000,     // oo###oo####oo...........
    0x20700000,     // oo#oo..oo###oo..........
    0x00380000,     // ooo.....oo###oo.........
    0x001c0000,     // o........oo###oo........
    0x000e0000,     // ..........oo###oo.......
    0x00000000,     // ...........oooo.........
};

static const uint32_t* gHiresArrow_Planes[2] = {
    gHiresArrow_Plane0,
    gHiresArrow_Plane1
};

static const int gHiresArrow_Width = 32;
static const int gHiresArrow_Height = 16;


// Doubles the width of the 640 pixel arrow for displays with 1280 pixels per line. 64 x 16
// pixels.
static uint32_t gSuperHiresArrow_Plane0[2 * 16];
static uint32_t gSuperHiresArrow_Plane1[2 * 16];

static const uint32_t* gSuperHiresArrow_Planes[2] = {
    gSuperHiresArrow_Plane0,
    gSuperHiresArrow_Plane1
};

static void _double_width(uint32_t* _Nonnull dst, const uint32_t* _Nonnull src, int height)
{
    for (int y = 0; y < height; y++) {
        dst[0] = 0;
        dst[1] = 0;
        for (int x = 0; x < 64; x++) {
            if ((src[y] & (0x80000000ul >> (x >> 1))) != 0) {
                dst[x >> 5] |= 0x80000000ul >> (x & 31);
            }
        }
        dst += 2;
    }
}



static const char* _hid_device_type_string(int type)
{
    switch (type) {
        case HID_PORT_NONE:         return "none";
        case HID_PORT_MOUSE:        return "mouse";
        case HID_PORT_LIGHT_PEN:    return "light pen";
        case HID_PORT_PADDLE:       return "paddle";
        case HID_PORT_JOYSTICK:     return "joystick";
        default:                    return "??";
    }
}

// Selects the type of the device that is connected to the second game port.
static void _select_port_device(int fd, int type)
{
    if (fd_cntl(fd, HID_CMD_SET_PORT_DEVICE, 1, type) == 0) {
        printf("port #2: %s\n", _hid_device_type_string(type));
    }
    else {
        printf("port #2: %s: %s\n", _hid_device_type_string(type), strerror(errno));
    }
}

static int _get_display_width(void)
{
    gd_display_mode_t mode;
    const int fd = fs_open(NULL, "/dev/gd0", O_RDONLY);

    assert_int_ge(0, fd);
    assert_ok(fd_cntl(fd, GDC_GET_DISPLAY_INFO, GD_DISPLAY_MODE, &mode));
    assert_ok(fd_close(fd));

    return mode.width;
}

// Selects the image that is the best match for the size of the cursor pixels in the
// current display mode.
static void _select_cursor(int fd)
{
    hid_cursor_constraints_t cons;
    hid_cursor_t cursor;

    assert_ok(fd_cntl(fd, HID_CMD_GET_CURSOR_CONSTRAINTS, &cons));
    printf("Cursor: %dx%d to %dx%d pixels, shift: %d, %d\n",
        cons.minWidth, cons.minHeight, cons.maxWidth, cons.maxHeight, cons.xShift, cons.yShift);

    // Every display has to support this
    assert_true(cons.minWidth <= 16 && cons.maxWidth >= 16);
    assert_true(cons.minHeight <= 16 && cons.maxHeight >= 16);
    assert_int_eq(GD_COLOR_INDEX2, cons.pixelFormat[0]);

    // The number of cursor pixels per line tells us how wide a cursor pixel is
    const int pixelsPerLine = _get_display_width() >> cons.xShift;

    cursor.type = HID_STRUCTURE_TYPE_CURSOR;
    cursor.pixelFormat = cons.pixelFormat[0];
    if (pixelsPerLine >= 1280 && cons.maxWidth >= 2 * gHiresArrow_Width) {
        _double_width(gSuperHiresArrow_Plane0, gHiresArrow_Plane0, gHiresArrow_Height);
        _double_width(gSuperHiresArrow_Plane1, gHiresArrow_Plane1, gHiresArrow_Height);
        cursor.hotSpotX = 4;
        cursor.hotSpotY = 1;
        cursor.planes = (void**)gSuperHiresArrow_Planes;
        cursor.bytesPerRow = 8;
        cursor.width = 2 * gHiresArrow_Width;
        cursor.height = gHiresArrow_Height;
    }
    else if (pixelsPerLine >= 640 && cons.maxWidth >= gHiresArrow_Width) {
        cursor.hotSpotX = 2;
        cursor.hotSpotY = 1;
        cursor.planes = (void**)gHiresArrow_Planes;
        cursor.bytesPerRow = 4;
        cursor.width = gHiresArrow_Width;
        cursor.height = gHiresArrow_Height;
    }
    else {
        cursor.hotSpotX = 1;
        cursor.hotSpotY = 1;
        cursor.planes = (void**)gArrow_Planes;
        cursor.bytesPerRow = 2;
        cursor.width = gArrow_Width;
        cursor.height = gArrow_Height;
    }
    printf("Cursor image: %dx%d\n\n", (int)cursor.width, (int)cursor.height);
    assert_ok(fd_cntl(fd, HID_CMD_SET_CURSOR, &cursor));

    // Images that don't meet the constraints are rejected
    cursor.width = cons.maxWidth + 1;
    assert_int_eq(-1, fd_cntl(fd, HID_CMD_SET_CURSOR, &cursor));
    assert_int_eq(EINVAL, errno);
}

void hid_test(int argc, char *argv[])
{
    hid_event_t evt;
    bool mc_vis = true;
    bool done = false;

    // Read access for the events, write access for the cursor commands
    const int fd = fs_open(NULL, "/dev/hid", O_RDWR);
    assert_int_ge(0, fd);


    // Game port
    const int gp_count = fd_cntl(fd, HID_CMD_PORT_COUNT);
    assert_int_ge(0, gp_count);
    printf("\nGame Ports: %d\n", gp_count);

    for (int i = 0; i < gp_count; i++) {
        int type;
        did_t device_id;

        assert_int_ge(0, fd_cntl(fd, HID_CMD_PORT_DEVICE, i, &type, &device_id));
        printf("  #%d: %s [%u]\n", i + 1, _hid_device_type_string(type), device_id);
    }
    printf("\n\n");


    // Event loop
    printf("Press '1' to toggle mouse cursor visibility.\n");
    printf("Press '2' to hide mouse cursor until move.\n");
    printf("Press '3' to '7' to set port #2 to: none, mouse, light pen, paddle, joystick.\n");
    printf("Press 'q' to quit.\n\n");

    _select_cursor(fd);

    while (!done) {
        assert_int_ge(0, fd_cntl(fd, HID_CMD_GET_EVENT, &NANOTIME_INF, &evt));

        switch (evt.type) {
            case HID_EVENT_KEY_DOWN:
            case HID_EVENT_KEY_UP:
                printf("%s: $%hhx\tflags: $%hhx\tisRepeat: %s\n",
                      (evt.type == HID_EVENT_KEY_UP) ? "key-up" : "key-down",
                      (int)evt.data.key.keyCode,
                      (int)evt.data.key.flags, evt.data.key.isRepeat ? "true" : "false");

                if (evt.type == HID_EVENT_KEY_DOWN) {
                    switch (evt.data.key.keyCode) {
                        case KEY_Q:
                            done = true;
                            break;

                        case KEY_1:
                            if (mc_vis) {
                                assert_int_ge(0, fd_cntl(fd, HID_CMD_HIDE_CURSOR));
                                mc_vis = false;
                            }
                            else {
                                assert_int_ge(0, fd_cntl(fd, HID_CMD_SHOW_CURSOR));
                                mc_vis = true;
                            }
                            break;

                        case KEY_2:
                            assert_int_ge(0, fd_cntl(fd, HID_CMD_OBSCURE_CURSOR));
                            break;

                        case KEY_3:
                        case KEY_4:
                        case KEY_5:
                        case KEY_6:
                        case KEY_7:
                            // The key codes and the port types are consecutive numbers
                            if (!evt.data.key.isRepeat) {
                                _select_port_device(fd, HID_PORT_NONE + (evt.data.key.keyCode - KEY_3));
                            }
                            break;

                        default:
                            break;
                    }
                }
                break;
                
            case HID_EVENT_FLAGS_CHANGED:
                printf("flags-changed: $%hhx\n", evt.data.flags.flags);
                break;
                
            case HID_EVENT_MOUSE_UP:
            case HID_EVENT_MOUSE_DOWN:
                printf("%s: %d\tflags: $%hhx\t(%d, %d)\n",
                      (evt.type == HID_EVENT_MOUSE_UP) ? "mouse-up" : "mouse-down",
                      evt.data.mouse.buttonNumber,
                      (int)evt.data.mouse.flags,
                      evt.data.mouse.x,
                      evt.data.mouse.y);
                break;

            case HID_EVENT_MOUSE_MOVED:
                printf("mouse-moved\t(%d, %d)\n",
                      evt.data.mouseMoved.x,
                      evt.data.mouseMoved.y);
                break;

            case HID_EVENT_GPAD_UP:
            case HID_EVENT_GPAD_DOWN:
                printf("%s: %d\tflags: $%hhx\t(%d, %d)\n",
                      (evt.type == HID_EVENT_GPAD_UP) ? "joy-up" : "joy-down",
                      evt.data.gamepad.buttonNumber,
                      (int)evt.data.gamepad.flags,
                      evt.data.gamepad.dx,
                      evt.data.gamepad.dy);
                break;

            case HID_EVENT_GPAD_MOTION:
                printf("joy-motion\t(%d, %d)\n",
                      evt.data.gamepadMoved.dx,
                      evt.data.gamepadMoved.dy);
                break;

            default:
                printf("*** unknown\n");
        }
    }

    assert_int_ge(0, fd_cntl(fd, HID_CMD_FLUSH_EVENTS));
    assert_int_ge(0, fd_cntl(fd, HID_CMD_SET_CURSOR, NULL));
    fd_close(fd);
}


////////////////////////////////////////////////////////////////////////////////
// hid_last_test

static volatile int gFirstKeyCount;

static void wait_for_key_down(int fd)
{
    hid_event_t evt;

    do {
        assert_ok(fd_cntl(fd, HID_CMD_GET_EVENT, &NANOTIME_INF, &evt));
    } while (evt.type != HID_EVENT_KEY_DOWN || evt.data.key.isRepeat);
}

static void first_reader(void* _Nullable arg)
{
    wait_for_key_down((int)arg);
    gFirstKeyCount++;
}

// The last descriptor that was opened for reading gets the events. Interactive:
// the user has to press keys.
void hid_last_test(int argc, char *argv[])
{
    char line[80];
    vcpu_attr_t attr;
    nanotime_t delay;

    nanotime_from_ms(&delay, 100);

    // The first reader is blocked waiting for an event all the time
    const int fd1 = fs_open(NULL, "/dev/hid", O_RDWR);
    assert_int_ge(0, fd1);
    vcpu_attr_init(&attr);
    assert_not_null(vcpu_acquire(first_reader, (void*)fd1, &attr));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);

    const int fd2 = fs_open(NULL, "/dev/hid", O_RDONLY);
    assert_int_ge(0, fd2);

    // Opening for writing only doesn't redirect the events
    const int fd3 = fs_open(NULL, "/dev/hid", O_WRONLY);
    assert_int_ge(0, fd3);


    puts("Press 3 keys");
    for (int i = 0; i < 3; i++) {
        wait_for_key_down(fd2);
        printf("second reader: %d\n", i + 1);
    }
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(0, gFirstKeyCount);
    assert_ok(fd_close(fd3));


    // The first reader gets the events again. The pending ones are gone
    assert_ok(fd_close(fd2));
    clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    assert_int_eq(0, gFirstKeyCount);

    puts("Press 1 key");
    while (gFirstKeyCount == 0) {
        clock_sleep(CLOCK_MONOTONIC, 0, &delay);
    }
    puts("first reader: 1");


    // Closing a descriptor that isn't the last one changes nothing
    const int fd4 = fs_open(NULL, "/dev/hid", O_RDONLY);
    assert_int_ge(0, fd4);
    assert_ok(fd_close(fd1));
    puts("Press 1 key");
    wait_for_key_down(fd4);
    puts("last reader: 1");
    assert_ok(fd_close(fd4));


    // The console gets the events once all descriptors are closed
    puts("Type a line and press return");
    assert_not_null(fgets(line, sizeof(line), stdin));
    printf("console: %s", line);
}
