// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "IOHIDManagerPriv.h"
#include <assert.h>
#include <limits.h>
#include <driver/IOLib.h>
#include <driver/IORegistry.h>
#include <ext/bit.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <kern/kalloc.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <kpi/hid.h>
#include <process/kerneld.h>


IOHIDManagerRef gIOHIDManager;

extern const uint8_t gUSBHIDKeyFlags[256];
void _vbl_handler(IOHIDManagerRef _Nonnull self);
static void _collect_framebuffer_size(IOHIDManagerRef _Nonnull self);
static void _reports_collector_loop(IOHIDManagerRef _Nonnull self);
static void _key_repeat_due(IOHIDManagerRef _Nonnull self);


errno_t IOHIDManager_Create(IOHIDManagerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IOHIDManagerRef self = NULL;

    try(Object_Create(class(IOHIDManager), 0, (void**)&self));

    mtx_init(&self->mtx);
    wq_init(&self->reportsWaitQueue);

    self->reportSigs = sig_bit(SIGRPT) | sig_bit(SIGSCR);
    self->report.type = kIOHIDReportType_None;

    self->keyFlags = gUSBHIDKeyFlags;
    self->isMouseMoveReportingEnabled = false;
    self->hiddenCount = 0;
    // We set the initial mouse position to 2,2 to ensure that the whole mouse
    // cursor will show up in the top left screen corner (assuming that it's
    // hot spot offset will be 1,1 in hires pixels).
    self->mouse.x = 2;
    self->mouse.y = 2;


    // Create the HID event queue
    const size_t powOf2Capacity = pow2_ceil_sz(REPORT_QUEUE_MAX_EVENTS);
    
    try(kalloc_cleared(powOf2Capacity * sizeof(hid_event_t), (void**)&self->evqQueue));
    self->evqCapacity = powOf2Capacity;
    self->evqCapacityMask = powOf2Capacity - 1;
    self->evqReadIdx = 0;
    self->evqWriteIdx = 0;
    self->evqOverflowCount = 0;
    hid_evs_init(&self->evqSynth);
    cnd_init(&self->evqCnd);
    try(IOTimer_Create((IOTimerFunc)_key_repeat_due, self, &self->evqRepeatTimer));


    self->vblHandler.id = IRQ_ID_VBLANK;
    self->vblHandler.priority = IRQ_PRI_HIGHEST + 8;
    self->vblHandler.enabled = true;
    self->vblHandler.func = (irq_handler_func_t)_vbl_handler;
    self->vblHandler.arg = self;

    *pOutSelf = self;
    return EOK;

catch:
    if (self) {
        kfree(self->evqQueue);
        Object_Release(self);
    }
    *pOutSelf = NULL;
    return err;
}

errno_t IOHIDManager_Start(IOHIDManagerRef _Nonnull self)
{
    decl_try_err();

    // Create the event vcpu
    try(IOAcquireVirtualProcessor((vcpu_func_t)_reports_collector_loop, self, VCPU_QOS_REALTIME, VCPU_PRI_HIGHEST - 1, IO_ACQUIRE_RESUMED, &self->reportsCollector));


    // Enable VBL interrupts
    irq_add_handler(&self->vblHandler);

catch:
    return err;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: API
////////////////////////////////////////////////////////////////////////////////

void IOHIDManager_GetKeyRepeatDelays(IOHIDManagerRef _Nonnull self, nanotime_t* _Nullable pInitialDelay, nanotime_t* _Nullable pRepeatDelay)
{
    mtx_lock(&self->mtx);
    if (pInitialDelay) {
        *pInitialDelay = self->evqSynth.initialKeyRepeatDelay;
    }
    if (pRepeatDelay) {
        *pRepeatDelay = self->evqSynth.keyRepeatDelay;
    }
    mtx_unlock(&self->mtx);
}

// Returns true if 'delay' is a valid time value in the range [minMs, maxMs].
static bool _is_delay_in_range(const nanotime_t* _Nonnull delay, mseconds_t minMs, mseconds_t maxMs)
{
    nanotime_t lo, hi;

    if (delay->tv_nsec < 0 || delay->tv_nsec >= NSEC_PER_SEC) {
        return false;
    }

    nanotime_from_ms(&lo, minMs);
    nanotime_from_ms(&hi, maxMs);
    return (nanotime_ge(delay, &lo) && nanotime_le(delay, &hi)) ? true : false;
}

errno_t IOHIDManager_SetKeyRepeatDelays(IOHIDManagerRef _Nonnull self, const nanotime_t* _Nonnull initialDelay, const nanotime_t* _Nonnull repeatDelay)
{
    // The key repeat synthesizer requires a repeat delay > 0
    if (!_is_delay_in_range(initialDelay, KEY_REPEAT_INITIAL_DELAY_MIN_MS, KEY_REPEAT_INITIAL_DELAY_MAX_MS)
        || !_is_delay_in_range(repeatDelay, KEY_REPEAT_DELAY_MIN_MS, KEY_REPEAT_DELAY_MAX_MS)) {
        return EINVAL;
    }

    mtx_lock(&self->mtx);
    self->evqSynth.initialKeyRepeatDelay = *initialDelay;
    self->evqSynth.keyRepeatDelay = *repeatDelay;
    mtx_unlock(&self->mtx);

    return EOK;
}

// Returns true if the key 'keycode' is down. Key codes outside the key map are
// never down.
static inline bool KeyMap_IsKeyDown(const uint32_t* _Nonnull pKeyMap, hid_key_t keycode)
{
    if (keycode > 255) {
        return false;
    }

    const uint32_t wordIdx = keycode >> 5;
    const uint32_t bitIdx = keycode & 31;
    
    return (pKeyMap[wordIdx] & ((uint32_t)1 << bitIdx)) != 0 ? true : false;
}

// Returns the keycodes of the keys that are currently pressed. All pressed keys
// are returned if 'nKeysToCheck' is 0. Only the keys which are pressed and in the
// set 'pKeysToCheck' are returned if 'nKeysToCheck' is > 0. At most '*nKeysDown'
// keys are stored in 'pKeysDown'. Only the number of pressed keys is returned
// if 'pKeysDown' is NULL.
// This function returns the state of the keyboard hardware. This state is
// potentially (slightly) different from the state you get from inspecting the
// events in the event stream because the event stream lags the hardware state
// slightly.
void IOHIDManager_GetDeviceKeysDown(IOHIDManagerRef _Nonnull self, const hid_key_t* _Nullable pKeysToCheck, int nKeysToCheck, hid_key_t* _Nullable pKeysDown, int* _Nonnull nKeysDown)
{
    const bool checkAll = (nKeysToCheck <= 0 || pKeysToCheck == NULL) ? true : false;
    const int nKeys = (checkAll) ? 256 : nKeysToCheck;
    const int maxKeysDown = (pKeysDown) ? __max(*nKeysDown, 0) : INT_MAX;
    int oi = 0;

    mtx_lock(&self->mtx);
    for (int i = 0; i < nKeys && oi < maxKeysDown; i++) {
        const hid_key_t key = (checkAll) ? (hid_key_t)i : pKeysToCheck[i];

        if (KeyMap_IsKeyDown(self->keyMap, key)) {
            if (pKeysDown) {
                pKeysDown[oi] = key;
            }
            oi++;
        }
    }
    mtx_unlock(&self->mtx);
    
    *nKeysDown = oi;
}

errno_t IOHIDManager_SetCursor(IOHIDManagerRef _Nonnull self, const hid_cursor_t* _Nullable cursor)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    if (self->hidDisplay) {
        err = IOHIDDisplay_SetCursor(self->hidDisplay, cursor);
        if (cursor == NULL && err == EOK) {
            self->mouse.x = 0;
            self->mouse.y = 0;
            self->hiddenCount = 0;
            self->isMouseObscured = false;
        }
    }
    else {
        err = ENODEV;
    }
    mtx_unlock(&self->mtx);
    
    return err;
}


static bool _show_cursor(IOHIDManagerRef _Nonnull _Locked self)
{
    if (self->hiddenCount > 0) {
        self->hiddenCount--;
    }

    if (self->hiddenCount == 0) {
        if (self->hidDisplay) {
            IOHIDDisplay_UpdateCursor(
                self->hidDisplay, self->mouse.x, self->mouse.y,
                IOHID_CURSOR_CHANGE_POSITION | IOHID_CURSOR_CHANGE_VISIBILITY | IOHID_CURSOR_VISIBLE
            );
        }
        return true;
    }
    else {
        return false;
    }
}

void IOHIDManager_ShowCursor(IOHIDManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    if (_show_cursor(self)) {
        self->isMouseObscured = false;
    }
    mtx_unlock(&self->mtx);
}

void IOHIDManager_HideCursor(IOHIDManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    if (self->hiddenCount == 0 && self->hidDisplay) {
        IOHIDDisplay_UpdateCursor(self->hidDisplay, self->mouse.x, self->mouse.y, IOHID_CURSOR_CHANGE_VISIBILITY);
    }
    if (self->hiddenCount < INT_MAX) {
        self->hiddenCount++;
    }
    mtx_unlock(&self->mtx);
}

void IOHIDManager_ObscureCursor(IOHIDManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    if (self->hiddenCount == 0) {
        self->isMouseObscured = true;
        if (self->hidDisplay) {
            IOHIDDisplay_UpdateCursor(self->hidDisplay, self->mouse.x, self->mouse.y, IOHID_CURSOR_CHANGE_VISIBILITY);
        }
    }
    mtx_unlock(&self->mtx);
}

errno_t IOHIDManager_ShieldMouseCursor(IOHIDManagerRef _Nonnull self, int displayId, int x, int y, int width, int height)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    //XXX ignoring displayId for now
    if (self->hidDisplay) {
        IOHIDDisplay_ShieldCursor(self->hidDisplay, x, y, width, height);
    }
    else {
        err = ENODEV;
    }
    mtx_unlock(&self->mtx);

    return err;
}

// Returns the current mouse location in screen space.
void IOHIDManager_GetMouseDevicePosition(IOHIDManagerRef _Nonnull self, int* _Nonnull pOutX, int* _Nonnull pOutY)
{
    mtx_lock(&self->mtx);
    *pOutX = self->mouse.x;
    *pOutY = self->mouse.y;
    mtx_unlock(&self->mtx);
}

// Returns a bit mask of all the mouse buttons that are currently pressed.
uint32_t IOHIDManager_GetMouseDeviceButtonsDown(IOHIDManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const uint32_t buttons = self->mouse.buttons;
    mtx_unlock(&self->mtx);

    return buttons;
}

#if __IOGPBUS__ > 0
// Returns a strong reference to the game port bus or NULL if there is none.
// The game port bus functions must be called without holding the HID manager
// lock: IOGPBus_SetPortDevice() terminates and launches drivers while it holds
// the bus lock and this triggers the HID manager's driver matching callback,
// which takes the HID manager lock (lock order: bus -> registry -> HID manager).
static IOGPBusRef _Nullable _copy_game_port_bus(IOHIDManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    IOGPBusRef bus = (self->gamePortBus) ? Object_Retain(self->gamePortBus) : NULL;
    mtx_unlock(&self->mtx);

    return bus;
}

size_t IOHIDManager_GetPortCount(IOHIDManagerRef _Nonnull self)
{
    IOGPBusRef bus = _copy_game_port_bus(self);
    size_t count = 0;

    if (bus) {
        count = IOGPBus_GetPortCount(bus);
        Object_Release(bus);
    }

    return count;
}

errno_t IOHIDManager_GetPortDevice(IOHIDManagerRef _Nonnull self, int port, int* _Nullable pOutType, did_t* _Nullable pOutId)
{
    IOGPBusRef bus = _copy_game_port_bus(self);
    errno_t err = ENODEV;

    if (bus) {
        err = IOGPBus_GetPortDevice(bus, port, pOutType, pOutId);
        Object_Release(bus);
    }

    return err;
}

errno_t IOHIDManager_SetPortDevice(IOHIDManagerRef _Nonnull self, int port, int type)
{
    IOGPBusRef bus = _copy_game_port_bus(self);
    errno_t err = ENODEV;

    if (bus) {
        err = IOGPBus_SetPortDevice(bus, port, type);
        Object_Release(bus);
    }

    return err;
}

errno_t IOHIDManager_GetPortForDeviceId(IOHIDManagerRef _Nonnull self, did_t id, int* _Nonnull pOutPort)
{
    IOGPBusRef bus = _copy_game_port_bus(self);
    errno_t err = ENODEV;

    if (bus) {
        err = IOGPBus_GetPortForDeviceId(bus, id, pOutPort);
        Object_Release(bus);
    }

    return err;
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Event Queue
////////////////////////////////////////////////////////////////////////////////

static bool _is_active_reader(IOHIDManagerRef _Nonnull _Locked self, const hid_reader_t* _Nonnull reader)
{
    return ((const hid_reader_t*)self->readers.last == reader) ? true : false;
}

// Wakes up everyone who is waiting for an event. Only the active reader is told since
// all events belong to it. A change of the active reader doesn't need this because it
// drops all pending events.
static void _events_available(IOHIDManagerRef _Nonnull _Locked self)
{
    hid_reader_t* reader = (hid_reader_t*)self->readers.last;

    cnd_broadcast_with_boost(&self->evqCnd, VCPU_PRI_HIGHEST);
    if (reader) {
        EventSource_PostReadable(&reader->source, 1, VCPU_PRI_HIGHEST);
    }
}

static void _flush_events(IOHIDManagerRef _Nonnull _Locked self)
{
    self->evqReadIdx = 0;
    self->evqWriteIdx = 0;
    hid_evs_reset(&self->evqSynth);
}

// Makes 'reader' the active reader. Pending events are dropped because they were
// meant for the previous reader.
void IOHIDManager_AddReader(IOHIDManagerRef _Nonnull self, hid_reader_t* _Nonnull reader)
{
    EventSource_Init(&reader->source);

    mtx_lock(&self->mtx);
    deque_add_last(&self->readers, &reader->qe);
    _flush_events(self);
    mtx_unlock(&self->mtx);
}

// Removes 'reader'. If it is the active reader then the reader that was active
// before it becomes active again and the pending events are dropped.
void IOHIDManager_RemoveReader(IOHIDManagerRef _Nonnull self, hid_reader_t* _Nonnull reader)
{
    mtx_lock(&self->mtx);
    if (_is_active_reader(self, reader)) {
        _flush_events(self);
    }
    deque_remove(&self->readers, &reader->qe);
    mtx_unlock(&self->mtx);

    EventSource_Deinit(&reader->source);
}

// Removes all events from the queue. Does nothing if 'reader' is not the active
// reader since the events belong to someone else in this case.
void IOHIDManager_FlushEvents(IOHIDManagerRef _Nonnull self, const hid_reader_t* _Nonnull reader)
{
    mtx_lock(&self->mtx);
    if (_is_active_reader(self, reader)) {
        _flush_events(self);
    }
    mtx_unlock(&self->mtx);
}

// Queues the given event. The event is dropped if the queue is full. Note that
// this may drop the key up event of a key whose key down event is in the queue.
// We drop the new event rather than the oldest one because dropping the oldest
// one would cut off the beginning of a command that the user has typed ahead:
// 'echo delete foo' could turn into 'delete foo' and the shell would execute it.
// NOTE: this function does not wake up anyone. The caller must call
// _events_available() before dropping the lock.
static void _queue_event(IOHIDManagerRef _Nonnull _Locked self, int type, did_t driverId, const hid_event_data_t* _Nonnull pEventData)
{
    if (EVQ_WRITABLE_COUNT() > 0) {
        hid_event_t* pe = &self->evqQueue[self->evqWriteIdx++ & self->evqCapacityMask];

        pe->type = type;
        pe->driverId = driverId;
        pe->eventTime = self->now;
        pe->data = *pEventData;
    }
    else {
        self->evqOverflowCount++;
    }
}

void IOHIDManager_PostEvent(IOHIDManagerRef _Nonnull self, int type, did_t driverId, const hid_event_data_t* _Nonnull pEventData)
{
    mtx_lock(&self->mtx);
    clock_gettime(g_mono_clock, &self->now);
    _queue_event(self, type, driverId, pEventData);
    _events_available(self);
    mtx_unlock(&self->mtx);
}

// Returns true if a key repeat is due or will be due in the future.
static bool _get_next_key_repeat(IOHIDManagerRef _Nonnull _Locked self, nanotime_t* _Nonnull pOutDeadline)
{
    hid_key_t keyCode;

    // See IOHIDManager_GetNextEvent() on why we have to look at the key map
    return hid_evs_get_next_repeat(&self->evqSynth, pOutDeadline, &keyCode)
        && (keyCode > 255 || KeyMap_IsKeyDown(self->keyMap, keyCode));
}

// Invoked by the key repeat timer. Does not generate an event. The reader does this
// when it asks for the next event. So repeats never pile up if it stops reading.
static void _key_repeat_due(IOHIDManagerRef _Nonnull self)
{
    hid_reader_t* reader;
    nanotime_t deadline;

    mtx_lock(&self->mtx);
    reader = (hid_reader_t*)self->readers.last;

    // The deadline has moved if someone else has consumed the repeat in the meantime.
    // Post in this case too because the check of the source starts the timer again
    if (reader && _get_next_key_repeat(self, &deadline)) {
        EventSource_PostReadable(&reader->source, 1, VCPU_PRI_HIGHEST);
    }
    mtx_unlock(&self->mtx);
}

size_t IOHIDManager_GetAvailableEventCount(IOHIDManagerRef _Nonnull self, const hid_reader_t* _Nonnull reader)
{
    size_t count = 0;
    nanotime_t deadline, now;

    mtx_lock(&self->mtx);
    if (_is_active_reader(self, reader)) {
        count = EVQ_READABLE_COUNT();

        if (count == 0 && _get_next_key_repeat(self, &deadline)) {
            clock_gettime(g_mono_clock, &now);

            if (nanotime_ge(&now, &deadline)) {
                count = 1;
            }
            else {
                IOTimer_Schedule(self->evqRepeatTimer, &deadline);
            }
        }
    }
    mtx_unlock(&self->mtx);

    return count;
}

// Dequeues and returns the next available event or ETIMEDOUT if no event is
// available and a timeout > 0 was specified. Returns EAGAIN if no event is
// available and the timeout is 0. Returns EABORTED if the wait was aborted.
// No event is ever available to a reader that isn't the active reader.
errno_t IOHIDManager_GetNextEvent(IOHIDManagerRef _Nonnull self, const hid_reader_t* _Nonnull reader, const nanotime_t* _Nonnull timeout, hid_event_t* _Nonnull evt)
{
    decl_try_err();
    nanotime_t deadline;

    mtx_lock(&self->mtx);
    for (;;) {
        const hid_event_t* queue_evt = NULL;
        hid_action_t t = HIDSynth_Wait;

        // The active reader may change while we are waiting. The key repeats
        // belong to the active reader too
        if (_is_active_reader(self, reader)) {
            if (EVQ_READABLE_COUNT() > 0) {
                queue_evt = &self->evqQueue[self->evqReadIdx & self->evqCapacityMask];
            }

            t = hid_evs_tickle(&self->evqSynth, queue_evt, &self->evqSynthResult);
        }

        if (t == HIDSynth_UseEvent) {
            *evt = *queue_evt;
            self->evqReadIdx++;
            break;
        }
        if (t == HIDSynth_MakeRepeat) {
            // Stop repeating if the key is no longer pressed. This happens if the
            // key up event was dropped because the event queue was full. The key
            // map is always up to date. However it doesn't track key codes > 255
            const hid_key_t keyCode = self->evqSynthResult.keyCode;

            if (keyCode <= 255 && !KeyMap_IsKeyDown(self->keyMap, keyCode)) {
                hid_evs_reset(&self->evqSynth);
                continue;
            }

            evt->type = HID_EVENT_KEY_DOWN;
            evt->driverId = 0;
            evt->eventTime = self->evqSynthResult.deadline;
            evt->data.key.flags = self->evqSynthResult.flags;
            evt->data.key.keyCode = self->evqSynthResult.keyCode;
            evt->data.key.isRepeat = true;
            break;
        }

        // Give up if the caller's timeout has expired. Note that we can not
        // rely on cnd_timedwait() returning ETIMEDOUT for this: the wait below
        // may end at the key repeat deadline, which comes before the caller's
        // timeout, and a zero timeout must not wait at all.
        nanotime_t now;

        clock_gettime(g_mono_clock, &now);
        if (nanotime_ge(&now, timeout)) {
            err = (nanotime_isset(timeout)) ? ETIMEDOUT : EAGAIN;
            break;
        }

        if (t == HIDSynth_Wait) {
            deadline = *timeout;
        }
        else {
            deadline = (nanotime_lt(&self->evqSynthResult.deadline, timeout)) ? self->evqSynthResult.deadline : *timeout;
        }


        // A timeout means that we should re-evaluate the key repeat state and
        // the caller's timeout
        err = cnd_timedwait_abortable(&self->evqCnd, &self->mtx, &deadline);
        if (err == ETIMEDOUT) {
            err = EOK;
        }
        else if (err != EOK) {
            break;
        }
    }
    mtx_unlock(&self->mtx);

    return err;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Event Generation and Posting
////////////////////////////////////////////////////////////////////////////////

// Reports a key down or up from a keyboard device. This function updates the
// state of the logical keyboard and it posts a suitable keyboard event to the
// event queue.
static void _post_key_event(IOHIDManagerRef _Nonnull _Locked self, const IOHIDReport* _Nonnull report)
{
    // Update the key map
    // Key codes outside the key map are posted but not tracked in the key map
    const uint16_t keyCode = report->data.key.keyCode;

    if (keyCode <= 255) {
        const uint32_t wordIdx = keyCode >> 5;
        const uint32_t bit = (uint32_t)1 << (keyCode & 31);

        if (report->type == kIOHIDReportType_KeyUp) {
            self->keyMap[wordIdx] &= ~bit;
        } else {
            self->keyMap[wordIdx] |= bit;
        }
    }


    // Update the modifier flags
    const uint32_t logModFlags = (keyCode <= 255) ? self->keyFlags[keyCode] & 0x1f : 0;
    const bool isModifierKey = (logModFlags != 0);    
    uint32_t modifierFlags = self->modifierFlags;

    if (isModifierKey) {
        const bool isRight = (keyCode <= 255) ? self->keyFlags[keyCode] & 0x80 : 0;
        const uint32_t devModFlags = (isRight) ? logModFlags << 16 : logModFlags << 24;

        if (report->type == kIOHIDReportType_KeyUp) {
            modifierFlags &= ~logModFlags;
            modifierFlags &= ~devModFlags;
        } else {
            modifierFlags |= logModFlags;
            modifierFlags |= devModFlags;
        }
        self->modifierFlags = modifierFlags;
    }


    // Generate and post the keyboard event
    const uint32_t keyFunc = (keyCode <= 255) ? self->keyFlags[keyCode] & 0x60 : 0;
    const uint32_t flags = modifierFlags | keyFunc;
    int evtType;
    hid_event_data_t evt;

    if (!isModifierKey) {
        evtType = (report->type == kIOHIDReportType_KeyUp) ? HID_EVENT_KEY_UP : HID_EVENT_KEY_DOWN;
    } else {
        evtType = HID_EVENT_FLAGS_CHANGED;
    }
    evt.key.flags = flags;
    evt.key.keyCode = keyCode;
    evt.key.isRepeat = false;

    _queue_event(self, evtType, 0, &evt);
}

// Posts suitable mouse events to the event queue.
static void _post_mouse_event(IOHIDManagerRef _Nonnull _Locked self, bool hasPositionChange, bool hasButtonsChange, uint32_t oldButtonsDown)
{
    if (hasButtonsChange) {
        int evtType;
        hid_event_data_t evt;

        // Generate mouse button up/down events
        // XXX should be able to ask the mouse input driver how many buttons it supports
        for (int i = 0; i < 3; i++) {
            const uint32_t old_down = oldButtonsDown & (1 << i);
            const uint32_t new_down = self->mouse.buttons & (1 << i);
            
            if (old_down ^ new_down) {
                if (old_down == 0 && new_down != 0) {
                    evtType = HID_EVENT_MOUSE_DOWN;
                } else {
                    evtType = HID_EVENT_MOUSE_UP;
                }
                evt.mouse.buttonNumber = i;
                evt.mouse.flags = self->modifierFlags;
                evt.mouse.x = self->mouse.x;
                evt.mouse.y = self->mouse.y;
                _queue_event(self, evtType, 0, &evt);
            }
        }
    }
    
    if (hasPositionChange && self->isMouseMoveReportingEnabled) {
        hid_event_data_t evt;

        evt.mouseMoved.flags = self->modifierFlags;
        evt.mouseMoved.x = self->mouse.x;
        evt.mouseMoved.y = self->mouse.y;
        _queue_event(self, HID_EVENT_MOUSE_MOVED, 0, &evt);
    }
}

// Reports a change in the state of a gamepad style device. Posts suitable events
// to the event queue.
static void _post_gamepad_event(IOHIDManagerRef _Nonnull _Locked self, gamepad_state_t* _Nonnull gp, const IOHIDReport* _Nonnull report)
{
    did_t did = gp->slot.id;

    // Generate button up/down events
    const uint32_t oldButtons = gp->buttons;

    if (report->data.joy.buttons != oldButtons) {
        // XXX should be able to ask the joystick input driver how many buttons it supports
        for (int i = 0; i < 2; i++) {
            const uint32_t old_down = oldButtons & (1 << i);
            const uint32_t new_down = report->data.joy.buttons & (1 << i);
            int evtType;
            hid_event_data_t evt;

            if (old_down ^ new_down) {
                if (old_down == 0 && new_down != 0) {
                    evtType = HID_EVENT_GPAD_DOWN;
                } else {
                    evtType = HID_EVENT_GPAD_UP;
                }

                evt.gamepad.buttonNumber = i;
                evt.gamepad.flags = self->modifierFlags;
                evt.gamepad.dx = report->data.joy.x;
                evt.gamepad.dy = report->data.joy.y;
                _queue_event(self, evtType, did, &evt);
            }
        }
    }
    
    
    // Generate motion events
    const int16_t diffX = report->data.joy.x - gp->x;
    const int16_t diffY = report->data.joy.y - gp->y;
    
    if (diffX != 0 || diffY != 0) {
        hid_event_data_t evt;

        evt.gamepadMoved.dx = report->data.joy.x;
        evt.gamepadMoved.dy = report->data.joy.y;
        _queue_event(self, HID_EVENT_GPAD_MOTION, did, &evt);
    }

    gp->x = report->data.joy.x;
    gp->y = report->data.joy.y;
    gp->buttons = report->data.joy.buttons;
}


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: HID Reports Collector
////////////////////////////////////////////////////////////////////////////////

IOCATS_DEF(g_hid_cats, IOHID_KEYBOARD, IOHID_KEYPAD, IOHID_MOUSE, IOHID_LIGHTPEN,
    IOHID_STYLUS, IOHID_TRACKBALL, IOHID_ANALOG_JOYSTICK, IOHID_DIGITAL_JOYSTICK,
    IOHID_DISPLAY, IOBUS_GP);

IOCATS_DEF(g_gamepad_cats, IOHID_ANALOG_JOYSTICK, IOHID_DIGITAL_JOYSTICK);

IOCATS_DEF(g_pointing_device_cats, IOHID_MOUSE, IOHID_TRACKBALL, IOHID_LIGHTPEN,
    IOHID_STYLUS);

//XXX temporary. Devices that do not signal by themselves yet: paddle and light pen
IOCATS_DEF(g_polled_cats, IOHID_ANALOG_JOYSTICK, IOHID_LIGHTPEN);


// Called when an input device has a new report available. Marks the device and
// wakes up the reports collector. Does nothing if the device isn't connected. The
// collector picks up the state of a device right after it has been connected, so
// it's fine to lose a signal that comes in before that.
// @Entry Condition: may be called from the interrupt context
void IOHIDManager_Signal(IOHIDManagerRef _Nonnull self, did_t driverId)
{
    hid_slot_t* slot = NULL;

    // 0 marks a free slot
    if (driverId == 0) {
        return;
    }

    const unsigned sim = irq_disable();
    if (self->kb.id == driverId) {
        slot = &self->kb;
    }
    for (int i = 0; i < MAX_POINTING_DEVICES && slot == NULL; i++) {
        if (self->mouse.dev[i].slot.id == driverId) {
            slot = &self->mouse.dev[i].slot;
        }
    }
    for (int i = 0; i < MAX_GAME_PADS && slot == NULL; i++) {
        if (self->gamepad[i].slot.id == driverId) {
            slot = &self->gamepad[i].slot;
        }
    }

    if (slot) {
        slot->isPending = true;
        vcpu_send_signal(self->reportsCollector, SIGRPT);
    }
    irq_restore(sim);
}

// Returns true if the device has a report available and removes the mark. Must be
// called before getting the report: a change that comes in while we are getting
// the report marks the device again and thus it isn't lost.
static bool _take_pending(hid_slot_t* _Nonnull slot)
{
    if (slot->isPending) {
        slot->isPending = false;
        return true;
    }
    else {
        return false;
    }
}

// Opens the input driver and assigns it to the free slot 'slot'. Marks the device
// to ensure that we pick up its current state.
static errno_t _connect_slot(IOHIDManagerRef _Nonnull _Locked self, hid_slot_t* _Nonnull slot, IODriverRef _Nonnull driver)
{
    const errno_t err = IODriver_Open(driver, O_RDWR);

    if (err == EOK) {
        slot->drv = Object_Retain(driver);

        const unsigned sim = irq_disable();
        slot->id = IODriver_GetId(driver);
        slot->isPending = true;
        slot->needsPoll = IODriver_HasSomeCategories(driver, g_polled_cats);
        irq_restore(sim);

        vcpu_send_signal(self->reportsCollector, SIGRPT);
    }

    return err;
}

// Frees the slot and closes the input driver that was assigned to it.
static void _disconnect_slot(IOHIDManagerRef _Nonnull _Locked self, hid_slot_t* _Nonnull slot)
{
    IODriverRef driver = (IODriverRef)slot->drv;

    const unsigned sim = irq_disable();
    slot->id = 0;
    slot->isPending = false;
    slot->needsPoll = false;
    irq_restore(sim);
    slot->drv = NULL;

    IODriver_Close(driver);
    Object_Release(driver);
}

// Connects the given HID input driver or framebuffer to the HID manager by
// opening a channel to it.
static void _connect_driver(IOHIDManagerRef _Nonnull _Locked self, IODriverRef _Nonnull driver)
{
    decl_try_err();

    if (self->kb.drv == NULL && IODriver_HasCategory(driver, IOHID_KEYBOARD)) {
        (void)_connect_slot(self, &self->kb, driver);
    }
    else if (self->mouse.devCount < MAX_POINTING_DEVICES && IODriver_HasSomeCategories(driver, g_pointing_device_cats)) {
        for (int i = 0; i < MAX_POINTING_DEVICES; i++) {
            pointing_device_t* pd = &self->mouse.dev[i];

            if (pd->slot.drv == NULL) {
                pd->buttons = 0;
                err = _connect_slot(self, &pd->slot, driver);
                if (err == EOK) {
                    self->mouse.devCount++;
                }
                break;
            }
        }
    }
    else if (self->gamepadCount < MAX_GAME_PADS && IODriver_HasSomeCategories(driver, g_gamepad_cats)) {
        for (int i = 0; i < MAX_GAME_PADS; i++) {
            gamepad_state_t* gp = &self->gamepad[i];

            if (gp->slot.drv == NULL) {
                gp->x = 0;
                gp->y = 0;
                gp->buttons = 0;
                err = _connect_slot(self, &gp->slot, driver);
                if (err == EOK) {
                    self->gamepadCount++;
                }
                break;
            }
        }
    }
    else if (self->hidDisplay == NULL && IODriver_HasCategory(driver, IOHID_DISPLAY)) {
        // Open a connection to the newly discovered HID display
        err = IODriver_Open(driver, O_RDWR);
        if (err == EOK) {
            self->hidDisplay = Object_Retain(driver);
            IOHIDDisplay_SetChangeSignal(self->hidDisplay, self->reportsCollector, SIGSCR);
            _collect_framebuffer_size(self);
        }
    }
#if __IOGPBUS__ > 0
    else if (self->gamePortBus == NULL && IODriver_HasCategory(driver, IOBUS_GP)) {
        // Pick up the game port bus controller
        err = EOK; // Driver_Open(driver, O_RDWR);
        if (err == EOK) {
            self->gamePortBus = Object_Retain(driver);
        }
    }
#endif
}

// Disconnects the given HID driver or framebuffer.
static void _disconnect_driver(IOHIDManagerRef _Nonnull _Locked self, IODriverRef _Nonnull driver)
{
#if __IOGPBUS__ > 0
    if ((IODriverRef)self->gamePortBus == driver) {
        // Not closing the bus because _connect_driver() does not open it
        Object_Release(driver);
        self->gamePortBus = NULL;
        return;
    }
#endif

    if ((IODriverRef)self->kb.drv == driver) {
        _disconnect_slot(self, &self->kb);
        return;
    }
    
    if ((IODriverRef)self->hidDisplay == driver) {
        IOHIDDisplay_SetChangeSignal(self->hidDisplay, NULL, 0);

        IODriver_Close(driver);
        Object_Release(driver);
        self->hidDisplay = NULL;
        hid_rect_set_empty(&self->screenBounds);
        return;
    }

    for (int i = 0; i < MAX_POINTING_DEVICES; i++) {
        pointing_device_t* pd = &self->mouse.dev[i];

        if ((IODriverRef)pd->slot.drv == driver) {
            _disconnect_slot(self, &pd->slot);
            pd->buttons = 0;
            self->mouse.devCount--;

            // Release the buttons that were held down on this device
            vcpu_send_signal(self->reportsCollector, SIGRPT);
            break;
        }
    }

    for (int i = 0; i < MAX_GAME_PADS; i++) {
        gamepad_state_t* gp = &self->gamepad[i];

        if ((IODriverRef)gp->slot.drv == driver) {
            _disconnect_slot(self, &gp->slot);
            self->gamepadCount--;
            break;
        }
    }
}

static void _matching_driver(IOHIDManagerRef _Nonnull self, IODriverRef _Nonnull driver, int action)
{
    mtx_lock(&self->mtx);

    switch (action) {
        case IOMATCH_STARTED:
            _connect_driver(self, driver);
            break;

        case IOMATCH_STOPPING:
            _disconnect_driver(self, driver);
            break;

        default:
            break;
    }

    mtx_unlock(&self->mtx);
}


//XXX temporary. Marks the devices that do not signal by themselves yet. See
//XXX kern/docs/HIDPlan.md
void _vbl_handler(IOHIDManagerRef _Nonnull self)
{
    bool doSignal = false;

    for (int i = 0; i < MAX_POINTING_DEVICES; i++) {
        if (self->mouse.dev[i].slot.needsPoll) {
            self->mouse.dev[i].slot.isPending = true;
            doSignal = true;
        }
    }
    for (int i = 0; i < MAX_GAME_PADS; i++) {
        if (self->gamepad[i].slot.needsPoll) {
            self->gamepad[i].slot.isPending = true;
            doSignal = true;
        }
    }

    if (doSignal) {
        vcpu_send_signal(self->reportsCollector, SIGRPT);
    }
}


static void _collect_keyboard_reports(IOHIDManagerRef _Nonnull _Locked self)
{
    if (!_take_pending(&self->kb)) {
        return;
    }

    for (;;) {
        IOHIDDevice_GetReport(self->kb.drv, &self->report);
                
        if (self->report.type == kIOHIDReportType_None) {
            break;
        }

        _post_key_event(self, &self->report);
    }
}

static void _collect_pointing_device_reports(IOHIDManagerRef _Nonnull _Locked self)
{
    const int16_t oldX = self->mouse.x;
    const int16_t oldY = self->mouse.y;
    const uint32_t oldButtonsDown = self->mouse.buttons;
    uint32_t newButtons = 0;

    // Collect the available reports from the devices that control the logical mouse
    // and compute the new logical mouse state. A button of the logical mouse is down
    // as long as it is down on at least one of the devices
    // Visit all slots because a disconnect may leave a hole in the array
    for (int i = 0; i < MAX_POINTING_DEVICES; i++) {
        pointing_device_t* pd = &self->mouse.dev[i];

        if (_take_pending(&pd->slot)) {
            int16_t dx, dy;
            uint32_t bt;

            IOHIDDevice_GetReport(pd->slot.drv, &self->report);

            switch (self->report.type) {
                case kIOHIDReportType_Mouse:
                    dx = self->report.data.mouse.dx;
                    dy = self->report.data.mouse.dy;
                    bt = self->report.data.mouse.buttons;
                    break;

                case kIOHIDReportType_LightPen:
                    dx = (self->report.data.lp.hasPosition) ? self->report.data.lp.x - self->mouse.x : 0;
                    dy = (self->report.data.lp.hasPosition) ? self->report.data.lp.y - self->mouse.y : 0;
                    bt = self->report.data.lp.buttons;
                    break;

                default:
                    dx = 0;
                    dy = 0;
                    bt = pd->buttons;
                    break;
            }

            // The mouse position stays unchanged while there is no screen
            if ((dx != 0 || dy != 0) && !hid_rect_is_empty(&self->screenBounds)) {
                const int mx = self->mouse.x + dx;
                const int my = self->mouse.y + dy;

                self->mouse.x = __min(__max(mx, self->screenBounds.l), self->screenBounds.r - 1);
                self->mouse.y = __min(__max(my, self->screenBounds.t), self->screenBounds.b - 1);
            }
            pd->buttons = bt;
        }

        newButtons |= pd->buttons;
    }
    self->mouse.buttons = newButtons;


    const bool hasButtonsChange = (oldButtonsDown != self->mouse.buttons);
    const bool hasPositionChange = (oldX != self->mouse.x || oldY != self->mouse.y);


    // Move the mouse cursor image on screen if the mouse position has changed
    if (hasPositionChange && self->hiddenCount == 0 && self->hidDisplay) {
        unsigned int flags = IOHID_CURSOR_CHANGE_POSITION;

        if (self->isMouseObscured) {
            flags |= IOHID_CURSOR_CHANGE_VISIBILITY;
            flags |= IOHID_CURSOR_VISIBLE;
            self->isMouseObscured = false;
        }
        IOHIDDisplay_UpdateCursor(self->hidDisplay, self->mouse.x, self->mouse.y, flags);
    }


    // Post mouse events
    _post_mouse_event(self, hasPositionChange, hasButtonsChange, oldButtonsDown);
}

static void _collect_gamepad_reports(IOHIDManagerRef _Nonnull _Locked self)
{
    // Visit all slots because a disconnect may leave a hole in the array
    for (int i = 0; i < MAX_GAME_PADS; i++) {
        gamepad_state_t* gp = &self->gamepad[i];

        if (_take_pending(&gp->slot)) {
            IOHIDDevice_GetReport(gp->slot.drv, &self->report);

            if (self->report.type != kIOHIDReportType_None) {
                _post_gamepad_event(self, gp, &self->report);
            }
        }
    }
}

static void _collect_framebuffer_size(IOHIDManagerRef _Nonnull self)
{
    bool hasChanged = false;
    int16_t w, h;

    if (self->hidDisplay == NULL) {
        return;
    }

    IOHIDDisplay_GetScreenResolution(self->hidDisplay, &w, &h);
    if (w <= 0 || h <= 0) {
        hid_rect_set_empty(&self->screenBounds);
        return;
    }

    self->screenBounds.l = 0;
    self->screenBounds.t = 0;
    self->screenBounds.r = w;
    self->screenBounds.b = h;

    if (self->mouse.x >= w) {
        self->mouse.x = w - 1;
        hasChanged = true;
    }
    if (self->mouse.y >= h) {
        self->mouse.y = h - 1;
        hasChanged = true;
    }

    if (hasChanged) {
        IOHIDDisplay_UpdateCursor(self->hidDisplay, self->mouse.x, self->mouse.y, IOHID_CURSOR_CHANGE_POSITION);
    }
}


static void _reports_collector_loop(IOHIDManagerRef _Nonnull self)
{
    sigset_t sigs = 0;

    IORegistry_StartMatching(gIORegistry, g_hid_cats, (IOMatchCallback)_matching_driver, self);

    mtx_lock(&self->mtx);

    for (;;) {
        self->report.type = kIOHIDReportType_None;
        clock_gettime(g_mono_clock, &self->now);


        if ((sigs & sig_bit(SIGSCR)) != 0) {
            _collect_framebuffer_size(self);
        }

        if ((sigs & sig_bit(SIGRPT)) != 0) {
            const uint16_t oldWriteIdx = self->evqWriteIdx;

            _collect_keyboard_reports(self);
            _collect_pointing_device_reports(self);
            _collect_gamepad_reports(self);

            // Not every report leads to an event. Only wake up the readers if there
            // is something to read
            if (self->evqWriteIdx != oldWriteIdx) {
                _events_available(self);
            }
        }


        mtx_unlock(&self->mtx);
        sigs = 0;
        vcpu_sigwait(&self->reportsWaitQueue, self->reportSigs, 0, TICKS_MAX, &sigs);
        mtx_lock(&self->mtx);
    }

    mtx_unlock(&self->mtx);
}


class_func_defs(IOHIDManager, Object,
);
