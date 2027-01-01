// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _KPI_HID_H
#define _KPI_HID_H 1

#include <kpi/gd_core.h>


//
// HID Manager
//
// The events go to the descriptor that was opened last for reading. The other
// descriptors receive no events until it is closed. Then the events go to the
// descriptor that was opened before it. Pending events are dropped whenever the
// receiver changes. Open the HID manager with O_WRONLY if you want to e.g. change
// the mouse cursor and you don't want to receive events.
//

// Dequeues and returns the next pending event from the event queue. Waits until
// an event arrives if none is pending and timeout is > 0. Returns ETIMEDOUT if
// no event has arrived before timeout. Returns EAGAIN if timeout is 0 and no
// event is pending. Note that this call disregards the O_NONBLOCK mode
// on the I/O channel.
// get_event(const nanotime_t* _Nonnull timeout, hid_event_t* _Nonnull evt)
#define HID_CMD_GET_EVENT \
IOCMD_MAKE(IOPROTO_HID, 1, _IOCMD_ACC_RD, 0)

// Removes all queued events from the event queue. Does nothing if the events
// currently go to another descriptor.
// flush_events(void)
#define HID_CMD_FLUSH_EVENTS \
IOCMD_MAKE(IOPROTO_HID, 2, _IOCMD_ACC_WR, 0)


// Returns the initial delay for automatic key repeats and the delay between
// successive synthesized key presses.
// get_key_repeat_delays(nanotime_t* _Nullable pInitialDelay, nanotime_t* _Nullable pRepeatDelay)
#define HID_CMD_KEY_REPEAT_DELAYS \
IOCMD_MAKE(IOPROTO_HID, 3, _IOCMD_ACC_RD, 0)

// Sets the initial delay for automatic key repeats and the delay between
// successive synthesized key presses. The initial delay must be in the range
// [200ms, 3s] and the repeat delay in the range [20ms, 2s]. Returns EINVAL
// otherwise.
// set_key_repeat_delays(const nanotime_t* _Nonnull initialDelay, const nanotime_t* _Nonnull repeatDelay)
#define HID_CMD_SET_KEY_REPEAT_DELAYS \
IOCMD_MAKE(IOPROTO_HID, 4, _IOCMD_ACC_WR, 0)


#define HID_CURSOR_MAX_PIXELFORMATS 4

// Describes what kind of mouse cursor the display supports. A cursor with 16x16 pixels
// is always supported.
typedef struct hid_cursor_constraints {
    int         minWidth, maxWidth;
    int         minHeight, maxHeight;
    int         xShift;         // Convert display coordinates to cursor coordinates by shifting display pixels by 'xShift'/'yShift' to get cursor coordinates
    int         yShift;
    gd_pixfmt_t pixelFormat[HID_CURSOR_MAX_PIXELFORMATS];   // Supported pixel formats. Filled from the start. Unused entries are 0
} hid_cursor_constraints_t;

// Returns the constraints for the image of the mouse cursor. They depend on the
// current display mode. E.g. a pixel of the cursor is twice as wide as a pixel of
// the display if 'xShift' is 1. Use this information to select a suitable image.
// get_cursor_constraints(hid_cursor_constraints_t* _Nonnull constraints)
#define HID_CMD_GET_CURSOR_CONSTRAINTS \
IOCMD_MAKE(IOPROTO_HID, 14, _IOCMD_ACC_RDWR, 0)


#define HID_STRUCTURE_TYPE_CURSOR   0

typedef struct hid_cursor {
    int                             type;
    int                             hotSpotX;       // in pixels of the cursor image
    int                             hotSpotY;
    const void* _Nonnull * _Nonnull planes;
    size_t                          bytesPerRow;
    size_t                          width;
    size_t                          height;
    gd_pixfmt_t                     pixelFormat;
} hid_cursor_t;

// Sets the appearance of the mouse cursor to the image described by the
// cursor structure 'cursor'. If 'cursor' is NULL then the cursor is removed
// from the screen and cursor related resources are freed.
// Returns EINVAL if the size or the pixel format isn't supported. See
// HID_CMD_GET_CURSOR_CONSTRAINTS. The image isn't changed when the display mode
// changes, even if its pixels have a different size from then on.
// Color index #0 is interpreted as transparent for all indexed pixel formats.
// set_cursor(const hid_cursor_t* _Nullable cursor)
#define HID_CMD_SET_CURSOR \
IOCMD_MAKE(IOPROTO_HID, 5, _IOCMD_ACC_WR, 0)

// Decrements the cursor hidden count and shows the cursor when the count hits 0.
//  show_cursor(void)
#define HID_CMD_SHOW_CURSOR \
IOCMD_MAKE(IOPROTO_HID, 6, _IOCMD_ACC_WR, 0)

// Hides the mouse cursor and increments a cursor hidden count. The cursor stays
// hidden until enough ShowCursor() calls have been made to balance the
// HideCursor() calls.
// hide_cursor(void)
#define HID_CMD_HIDE_CURSOR \
IOCMD_MAKE(IOPROTO_HID, 7, _IOCMD_ACC_WR, 0)

// Obscures the mouse cursor. This means that the mouse cursor is temporarily
// hidden until either the user moves the mouse or you call ShowCursor(). Note
// that this function does not increment the cursor hidden count.
// int obscure_cursor()
#define HID_CMD_OBSCURE_CURSOR \
IOCMD_MAKE(IOPROTO_HID, 8, _IOCMD_ACC_WR, 0)

// Shields or unshields the mouse cursor. Shielding a mouse cursor means that
// the mouse cursor is automatically hidden any time it intersects the provided
// rectangle. Unshielding means that the mouse cursor is made visible again,
// assuming that it isn't hidden for some other reason. The mouse cursor is
// shielded if 'width' and 'height' are greater than 0. Otherwise it is
// unshielded.
// Shielding is only necessary if the display driver implements the mouse cursor
// in software and you want to draw into the framebuffer. A hardware mouse cursor
// implementation will ignore the shielding rectangle since the hardware takes
// care of ensuring that drawing the mouse cursor and drawing into the
// framebuffer won't clash.
// The 'displayId' specifies the target display in a multi-monitor environment.
// It is always 0 for a single monitor environment.
// shield_cursor(int displayId, int x, int y, int width, int height)
#define HID_CMD_SHIELD_CURSOR \
IOCMD_MAKE(IOPROTO_HID, 9, _IOCMD_ACC_WR, 0)



//
// Game Port Bus Support (Platform Specific)
//

// Types of HID devices supported by the game port bus
#define HID_PORT_NONE       0
#define HID_PORT_MOUSE      1
#define HID_PORT_LIGHT_PEN  2
#define HID_PORT_PADDLE     3
#define HID_PORT_JOYSTICK   4

// Returns the number of ports supported by the game port bus.
// get_port_count(void) -> count
#define HID_CMD_PORT_COUNT \
IOCMD_MAKE(IOPROTO_HID, 10, _IOCMD_ACC_RD, 0)

// Returns the type of input device for a port and the driver id of the associated
// input driver. There are two ports: 0 and 1.
// get_port_device(int port, int* _Nullable pOutType, did_t* _Nullable pOutId)
#define HID_CMD_PORT_DEVICE \
IOCMD_MAKE(IOPROTO_HID, 11, _IOCMD_ACC_RD, 0)

// Selects the type of input device for a port. There are two port: 0 and 1.
// set_port_device(int port, int type)
#define HID_CMD_SET_PORT_DEVICE \
IOCMD_MAKE(IOPROTO_HID, 12, _IOCMD_ACC_WR, 0)

// Returns the number of the port to which the driver with the given driver id
// is connected. -1 is returned if the driver id doesn't refer to a driver that
// is connected to any of the game bus ports.
// get_port_for_device_id(did_t id, int* _Nonnull pOutPort)
#define HID_CMD_PORT_FOR_DEVICE \
IOCMD_MAKE(IOPROTO_HID, 13, _IOCMD_ACC_RD, 0)

#endif /* _KPI_HID_H */
