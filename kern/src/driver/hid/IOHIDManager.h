// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef IOHIDManager_h
#define IOHIDManager_h

#include <evm/EventSource.h>
#include <ext/queue.h>
#include <kern/errno.h>
#include <kobj/Object.h>
#include <kpi/gd_core.h>
#include <kpi/hid.h>
#include <kpi/hid_event.h>


final_class(IOHIDManager, Object);


// Someone who wants to receive events. The most recently added reader is the
// active reader and receives all events. The other readers receive nothing until
// they become the active reader again.
typedef struct hid_reader {
    deque_node_t    qe;
    EventSource     source;     // Observed by those who monitor the reader
} hid_reader_t;


extern IOHIDManagerRef gIOHIDManager;


extern errno_t IOHIDManager_Create(IOHIDManagerRef _Nullable * _Nonnull pOutSelf);
extern errno_t IOHIDManager_Start(IOHIDManagerRef _Nonnull self);


// Tells the HID manager that the input device with the driver id 'driverId' has a
// new report available. The HID manager will call getReport() on the device soon.
// Does nothing if the device isn't connected to the HID manager. May be called from
// the interrupt context. Drivers should use IOHIDDevice_Signal() instead.
extern void IOHIDManager_Signal(IOHIDManagerRef _Nonnull self, did_t driverId);


// Configuring the keyboard
extern void IOHIDManager_GetKeyRepeatDelays(IOHIDManagerRef _Nonnull self, nanotime_t* _Nullable pInitialDelay, nanotime_t* _Nullable pRepeatDelay);
// Returns EINVAL if a delay is outside of the range documented in evs.h.
extern errno_t IOHIDManager_SetKeyRepeatDelays(IOHIDManagerRef _Nonnull self, const nanotime_t* _Nonnull initialDelay, const nanotime_t* _Nonnull repeatDelay);


// Returns the keyboard hardware state
extern void IOHIDManager_GetDeviceKeysDown(IOHIDManagerRef _Nonnull self, const hid_key_t* _Nullable pKeysToCheck, int nKeysToCheck, hid_key_t* _Nullable pKeysDown, int* _Nonnull nKeysDown);


// Mouse cursor state
extern errno_t IOHIDManager_GetCursorConstraints(IOHIDManagerRef _Nonnull self, hid_cursor_constraints_t* _Nonnull constraints);
extern errno_t IOHIDManager_SetCursor(IOHIDManagerRef _Nonnull self, const hid_cursor_t* _Nullable cursor);
extern void IOHIDManager_ShowCursor(IOHIDManagerRef _Nonnull self);
extern void IOHIDManager_HideCursor(IOHIDManagerRef _Nonnull self);
extern void IOHIDManager_ObscureCursor(IOHIDManagerRef _Nonnull self);
extern errno_t IOHIDManager_ShieldMouseCursor(IOHIDManagerRef _Nonnull self, int displayId, int x, int y, int width, int height);


// Returns the mouse hardware state
extern void IOHIDManager_GetMouseDevicePosition(IOHIDManagerRef _Nonnull self, int* _Nonnull pOutX, int* _Nonnull pOutY);
extern uint32_t IOHIDManager_GetMouseDeviceButtonsDown(IOHIDManagerRef _Nonnull self);


// Event queue
extern void IOHIDManager_AddReader(IOHIDManagerRef _Nonnull self, hid_reader_t* _Nonnull reader);
extern void IOHIDManager_RemoveReader(IOHIDManagerRef _Nonnull self, hid_reader_t* _Nonnull reader);
extern errno_t IOHIDManager_GetNextEvent(IOHIDManagerRef _Nonnull self, const hid_reader_t* _Nonnull reader, const nanotime_t* _Nonnull timeout, hid_event_t* _Nonnull evt);
extern void IOHIDManager_PostEvent(IOHIDManagerRef _Nonnull self, int type, did_t driverId, const hid_event_data_t* _Nonnull pEventData);
extern void IOHIDManager_FlushEvents(IOHIDManagerRef _Nonnull self, const hid_reader_t* _Nonnull reader);
// Returns the number of events that 'reader' is able to read without waiting. This
// includes a key repeat that is due. Does not consume anything. Makes sure that the
// source of the reader is posted when the next key repeat is due if no event is
// available right now.
extern size_t IOHIDManager_GetAvailableEventCount(IOHIDManagerRef _Nonnull self, const hid_reader_t* _Nonnull reader);


// Game port bus control
#if __IOGPBUS__ > 0
extern size_t IOHIDManager_GetPortCount(IOHIDManagerRef _Nonnull self);
extern errno_t IOHIDManager_GetPortDevice(IOHIDManagerRef _Nonnull self, int port, int* _Nullable pOutType, did_t* _Nullable pOutId);
extern errno_t IOHIDManager_SetPortDevice(IOHIDManagerRef _Nonnull self, int port, int type);
extern errno_t IOHIDManager_GetPortForDeviceId(IOHIDManagerRef _Nonnull self, did_t id, int* _Nonnull pOutPort);
#endif

#endif /* IOHIDManager_h */
