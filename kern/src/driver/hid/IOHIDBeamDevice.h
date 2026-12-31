// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef IOHIDBeamDevice_h
#define IOHIDBeamDevice_h

#include <driver/IODriver.h>
#include <kpi/gd_core.h>


// A HID beam device provides an abstraction over video hardware that allows a
// light pen driver to get the current position of the video beam.
//
// A beam device is an exclusive device.
//
open_class(IOHIDBeamDevice, IODriver,
);
open_class_funcs(IOHIDBeamDevice, IODriver,

    // Returns true and the screen position at which the light pen has seen the video
    // beam. Returns false and leaves 'x' and 'y' undefined if the light pen hasn't
    // seen the beam since the last frame. The position may be outside of the screen.
    // Must be called from a vertical blank interrupt handler. An override must be
    // short and it must not take any locks.
    // Override: Required
    // Default: Does nothing
    bool (*getBeamPosition)(void* _Nonnull self, int16_t* _Nonnull x, int16_t* _Nonnull y);
);


//
// Subclassers
//

#define IOHIDBeamDevice_GetBeamPosition(__self, __x, __y) \
invoke_n(getBeamPosition, IOHIDBeamDevice, __self, __x, __y)

#endif /* IOHIDBeamDevice_h */
