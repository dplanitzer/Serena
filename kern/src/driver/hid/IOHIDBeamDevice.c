// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IOHIDBeamDevice.h"

bool IOHIDBeamDevice_getBeamPosition(IOHIDBeamDeviceRef _Nonnull self, int16_t* _Nonnull x, int16_t* _Nonnull y)
{
    *x = 0;
    *y = 0;

    return false;
}


class_func_defs(IOHIDBeamDevice, IODriver,
func_def(getBeamPosition, IOHIDBeamDevice)
);
