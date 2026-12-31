// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef IOHIDDevice_h
#define IOHIDDevice_h

#include <driver/IODriver.h>
#include <kpi/hid.h>


// HID report types
typedef enum IOHIDReportType {
    kIOHIDReportType_None = 0,
    kIOHIDReportType_KeyDown,
    kIOHIDReportType_KeyUp,
    kIOHIDReportType_Mouse,
    kIOHIDReportType_GamePad,
    kIOHIDReportType_LightPen
} IOHIDReportType;


// HID report data
typedef struct IOHIDReportData_Key {
    uint16_t    keyCode;        // USB HID key scan code
} IOHIDReportData_Key;

typedef struct IOHIDReportData_Mouse {
    int16_t     dx;
    int16_t     dy;
    uint32_t    buttons;        // buttons pressed. 0: left, 1: right, 2: middle, ...
} IOHIDReportData_Mouse;

typedef struct IOHIDReportData_LightPen {
    int16_t     x;
    int16_t     y;
    uint32_t    buttons;        // buttons pressed. 0: left, 1: right, ...
    bool        hasPosition;    // true if the light pen triggered and a position could be sampled
} IOHIDReportData_LightPen;

typedef struct IOHIDReportData_GamePad {
    int16_t     x;              // (int16_t.min -> 100% left, 0 -> resting, int16_t.max -> 100% right)
    int16_t     y;              // (int16_t.min -> 100% up, 0 -> resting, int16_t.max -> 100% down)
    uint32_t    buttons;        // buttons pressed. 0: left, 1: right, ...
} IOHIDReportData_GamePad;

typedef union IOHIDReportData {
    IOHIDReportData_Key     key;
    IOHIDReportData_Mouse         mouse;
    IOHIDReportData_LightPen      lp;
    IOHIDReportData_GamePad      joy;
} IOHIDReportData;


// HID event
typedef struct IOHIDReport {
    int32_t         type;
    IOHIDReportData data;
} IOHIDReport;



// An input driver manages a specific input device. It detects changes to the state
// of the device and tells the HID manager about them. The HID manager then asks the
// driver for a report and turns it into events.
//
// The HID manager never polls a device. It is the job of the driver to notice that
// something has changed:
//
// - a driver installs an interrupt handler in its start() override and removes it
//   again in its stop() override. This is the interrupt of the device itself or the
//   vertical blank interrupt if the hardware has to be sampled.
// - the interrupt handler updates the state that is kept by the driver and it calls
//   IOHIDDevice_Signal() if the state is different from the previous one. It should do
//   as little work as possible and it must not signal if nothing has changed.
// - the HID manager calls getReport() on its own virtual processor. This function
//   creates a report from the state that is kept by the driver.
//
open_class(IOHIDDevice, IODriver,
);
open_class_funcs(IOHIDDevice, IODriver,

    // Fills in the provided report structure with the HID state of the device. Called
    // by the HID manager after the driver has called IOHIDDevice_Signal() and once
    // right after the HID manager has connected to the driver. This function shares
    // its data with the interrupt handler of the driver and has to protect it
    // accordingly.
    // A keyboard driver manages a queue of reports. It should dequeue and return the
    // oldest one. The HID manager calls this function until it returns a null report,
    // which means that the queue is empty. All other drivers return a report that
    // reflects the most recent state. The function is called just once in this case,
    // even if the driver has signaled several times in the meantime.
    // Override: required
    // Default: returns a null report
    void (*getReport)(void* _Nonnull self, IOHIDReport* _Nonnull report);
);


//
// Subclassers
//

// Tells the HID manager that the device has a new report available. The HID manager
// calls getReport() some time later. Several signals may be combined into a single
// getReport() call. Should only be called if the state of the device has changed.
// May be called from the interrupt context.
extern void IOHIDDevice_Signal(IOHIDDeviceRef _Nonnull self);


//
// Methods for use by the HID system.
//

#define IOHIDDevice_GetReport(__self, __report) \
invoke_n(getReport, IOHIDDevice, __self, __report)

#endif /* IOHIDDevice_h */
