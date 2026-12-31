// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "IOHIDDevice.h"
#include "IOHIDManager.h"


//
// MARK: -
// HID Manager API
//

void IOHIDDevice_getReport(IOHIDDeviceRef _Nonnull self, IOHIDReport* _Nonnull report)
{
    report->type = kIOHIDReportType_None;
}

errno_t IOHIDDevice_setReportTarget(IOHIDDeviceRef _Nonnull self, vcpu_t _Nullable vp, int signo)
{
    return ENOTSUP;
}


//
// MARK: -
// Subclassers
//

void IOHIDDevice_Signal(IOHIDDeviceRef _Nonnull self)
{
    IOHIDManager_Signal(gIOHIDManager, IODriver_GetId(self));
}


class_func_defs(IOHIDDevice, IODriver,
func_def(getReport, IOHIDDevice)
func_def(setReportTarget, IOHIDDevice)
);
