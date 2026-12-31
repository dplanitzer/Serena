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

#define PACK_U16(_15, _14, _13, _12, _11, _10, _9, _8, _7, _6, _5, _4, _3, _2, _1, _0) \
    (uint16_t)(((_15) << 15) | ((_14) << 14) | ((_13) << 13) | ((_12) << 12) | ((_11) << 11) |\
             ((_10) << 10) |  ((_9) <<  9) |  ((_8) <<  8) |  ((_7) <<  7) |  ((_6) <<  6) |\
              ((_5) <<  5) |  ((_4) <<  4) |  ((_3) <<  3) |  ((_2) <<  2) |  ((_1) <<  1) | (_0))

#define _ 0
#define o 1

#define ARROW_BITS_PLANE0 \
PACK_U16( o,o,_,_,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,_,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,o,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,o,o,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,o,o,o,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,o,o,o,o,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,o,o,o,o,o,_,_,_,_,_ ), \
PACK_U16( o,o,o,o,o,o,o,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,o,_,o,o,o,o,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,o,_,_,o,o,o,o,_,_,_,_,_,_,_,_ ), \
PACK_U16( o,_,_,_,_,o,o,o,o,_,_,_,_,_,_,_ ), \
PACK_U16( _,_,_,_,_,o,o,o,o,_,_,_,_,_,_,_ ), \
PACK_U16( _,_,_,_,_,_,o,o,o,_,_,_,_,_,_,_ ),
static const uint16_t gArrow_Plane0[] = {
    ARROW_BITS_PLANE0
};

#define ARROW_BITS_PLANE1 \
PACK_U16( _,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,_,_,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,_,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,_,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,o,_,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,o,o,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,o,o,o,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,o,o,o,o,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,o,o,o,o,o,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,o,o,o,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,o,_,o,o,_,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,o,_,_,_,o,o,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,_,_,_,_,o,o,_,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,_,_,_,_,_,o,o,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,_,_,_,_,_,o,o,_,_,_,_,_,_,_,_ ), \
PACK_U16( _,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_ ),
static const uint16_t gArrow_Plane1[] = {
    ARROW_BITS_PLANE1
};

static const uint16_t* gArrow_Planes[2] = {
    gArrow_Plane0,
    gArrow_Plane1
};

static const int gArrow_Width = 16;
static const int gArrow_Height = 16;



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

void hid_test(int argc, char *argv[])
{
    hid_cursor_t cursor;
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

    cursor.type = HID_STRUCTURE_TYPE_CURSOR;
    cursor.hotSpotX = 1;
    cursor.hotSpotY = 1;
    cursor.planes = (void**)gArrow_Planes;
    cursor.bytesPerRow = 2;
    cursor.width = HID_CURSOR_WIDTH;
    cursor.height = HID_CURSOR_HEIGHT;
    cursor.pixelFormat = HID_CURSOR_PIXELFORMAT;
    assert_int_ge(0, fd_cntl(fd, HID_CMD_SET_CURSOR, &cursor));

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
