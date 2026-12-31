// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef IOHIDManagerPriv_h
#define IOHIDManagerPriv_h

#include "IOHIDManager.h"
#include "evs.h"
#if __IOGPBUS__ > 0
#include "IOGPBus.h"
#endif
#include "IOHIDDevice.h"
#include "IOHIDDisplay.h"
#include <driver/IOTimer.h>
#include <hal/clock.h>
#include <hal/irq.h>
#include <kpi/hid_keys.h>
#include <sched/cnd.h>
#include <sched/mtx.h>
#include <sched/vcpu.h>


#define SIGRPT  0   /* at least one HID device has a report available */
#define SIGSCR  1   /* the screen configuration has changed */


// Size of the event queue. Must be a power of 2. Every key press takes up two
// events (key down and key up). The queue should be big enough to hold the text
// that a user types ahead while no application is reading events.
#define REPORT_QUEUE_MAX_EVENTS 128
#define MAX_GAME_PADS           2
#define MAX_POINTING_DEVICES    2
#define KEY_MAP_INTS_COUNT      (256/32)


typedef struct hid_rect {
    int16_t     l;
    int16_t     t;
    int16_t     b;
    int16_t     r;
} hid_rect_t;


// Connection to a HID input device. 'id' and 'isPending' are shared with the
// interrupt context: IOHIDManager_Signal() uses them to find a device and to mark
// it.
typedef struct hid_slot {
    IOHIDDeviceRef _Nullable    drv;
    volatile did_t              id;         // irq state: id of 'drv'; 0 -> slot is free
    volatile bool               isPending;  // irq state: 'drv' has a report available
    volatile bool               needsPoll;  //XXX temporary. irq state: 'drv' does not signal by itself yet
} hid_slot_t;


// A device that contributes to the state of the logical pointing device
typedef struct pointing_device {
    hid_slot_t  slot;
    uint32_t    buttons;    // buttons that are down according to the last report
} pointing_device_t;


// State of the logical pointing device (mouse)
typedef struct logical_mouse {
    pointing_device_t           dev[MAX_POINTING_DEVICES];
    int16_t                     devCount;
    uint32_t                    buttons;
    int16_t                     x;
    int16_t                     y;
} logical_mouse_t;


// State of a gamepad/joystick device
typedef struct gamepad_state {
    hid_slot_t  slot;
    int16_t     x;          // int16_t.min -> 100% left, 0 -> resting, int16_t.max -> 100% right
    int16_t     y;          // int16_t.min -> 100% up, 0 -> resting, int16_t.max -> 100% down
    uint32_t    buttons;    // Button #0 -> 0, Button #1 -> 1, ...
} gamepad_state_t;


// Explanation of logical keyboard/mouse device:
//
// The event driver maintains a logical keyboard and mouse device. These devices
// reflect the current state of the hardware as closely as possible and with as
// little latency as possible. So this state is maintained before the event queue.
// However these devices are logical in the sense that multiple hardware devices
// may contribute to their state. Eg multiple keyboards may contribute to the
// logical keyboard and multiple mice and other devices such as a joystick or
// light pen may contribute to the state of the logical mouse.
final_class_ivars(IOHIDManager, Object,
    mtx_t                       mtx;


    // HID devices and (conditionally) GamePort bus
    hid_slot_t                  kb;
//XXX fix me: can't have preprocessor checks in a class ivar section...
//#if __IOGPBUS__ > 0
    IOGPBusRef _Nullable        gamePortBus;
//#endif


    // HID display interface
    IOHIDDisplayRef _Nullable   hidDisplay;


    // HID reports collector
    vcpu_t _Nullable            reportsCollector;
    struct waitqueue            reportsWaitQueue;
    sigset_t                    reportSigs;
    IOHIDReport                 report;
    nanotime_t                  now;        // Current time from the viewpoint of the reports collector
    irq_handler_t               vblHandler;


    // Event queue
    cnd_t                       evqCnd;
    hid_evs_t                   evqSynth;
    hid_evs_res_t               evqSynthResult;
    uint16_t                    evqCapacity;
    uint16_t                    evqCapacityMask;
    uint16_t                    evqReadIdx;
    uint16_t                    evqWriteIdx;
    size_t                      evqOverflowCount;
    hid_event_t* _Nonnull       evqQueue;
    deque_t                     readers;    // Last one is the active reader.
    IOTimerRef _Nonnull         evqRepeatTimer; // Tells the event monitors that a key repeat is due


    // Keyboard Configuration
    const uint8_t*              keyFlags;


    // Mouse Configuration and Mouse Cursor
    hid_rect_t                  screenBounds;
    hid_rect_t                  shieldRect;
    hid_rect_t                  cursorBounds;   // updated only when needed
    int                         hiddenCount;
    bool                        isMouseObscured;
    bool                        isMouseMoveReportingEnabled;    // true if position-change-only mouse reports should be queued; false if we only care about mouse button changes


    // Logical Keyboard Device
    //
    // XXX A word on the key map:
    // The embedded map here is just a note for the future. In the future the map
    // will be in a sharable page. Apps will then be able to map that page read-only
    // via an iocall. The app will then be able to copy/scan the map as needed while
    // the input keyboard driver updates it.
    uint32_t                    keyMap[KEY_MAP_INTS_COUNT];    // keycode is the bit index. 1 -> key down; 0 -> key up
    uint32_t                    modifierFlags;


    // Logical Mouse Device
    logical_mouse_t             mouse;


    // Gamepad style devices
    size_t                      gamepadCount;
    gamepad_state_t             gamepad[MAX_GAME_PADS];
);


#define hid_rect_intersection(__a, __b, __r) \
do { \
(__r)->l = __max((__a)->l, (__b)->l); \
(__r)->t = __max((__a)->t, (__b)->t); \
(__r)->r = __min((__a)->r, (__b)->r); \
(__r)->b = __min((__a)->b, (__b)->b); \
} while (0)

#define hid_rect_intersects(__a, __b, __r) \
do { \
const int16_t __x0 = __max((__a)->l, (__b)->l); \
const int16_t __y0 = __max((__a)->t, (__b)->t); \
const int16_t __x1 = __min((__a)->r, (__b)->r); \
const int16_t __y1 = __min((__a)->b, (__b)->b); \
(__r) = (__x1 - __x0) > 0 && (__y1 - __y0) > 0; \
} while (0)

#define hid_rect_contains(__r, __x, __y) \
(((__x) >= (__r)->l && (__x) < (__r)->r && (__y) >= (__r)->t && (__y) < (__r)->b) ? true : false)

#define hid_rect_is_empty(__r) \
(((__r)->r <= (__r)->l || (__r)->b <= (__r)->t) ? true : false)

#define hid_rect_set_empty(__r) \
do { (__r)->l = 0; (__r)->t = 0; (__r)->b = 0; (__r)->r = 0; } while (0)


// Returns the number of events stored in the ring queue - aka the number of
// events that can be read from the queue.
// The indexes are free running 16 bit counters. The cast is needed because
// the subtraction is done in int and it would turn negative once the write
// index has wrapped around and the read index has not.
#define EVQ_READABLE_COUNT() \
((uint16_t)(self->evqWriteIdx - self->evqReadIdx))

// Returns the number of events that can be written to the queue.
#define EVQ_WRITABLE_COUNT() \
(self->evqCapacity - EVQ_READABLE_COUNT())

#endif /* IOHIDManagerPriv_h */
