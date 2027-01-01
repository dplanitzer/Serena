// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IOHIDHandler.h"
#include <ext/nanotime.h>
#include <kpi/fd.h>


errno_t IOHIDHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler)
{
    decl_try_err();
    struct IOHIDHandler* self;

    err = PseudoHandler_Create(class(IOHIDHandler), FD_TYPE_DEV, ip, flags, (HandlerRef*)&self);
    if (err == EOK) {
        // Opening the HID manager for reading redirects the events to us
        if ((flags & O_RDONLY) == O_RDONLY) {
            IOHIDManager_AddReader(gIOHIDManager, &self->reader);
        }
        *pOutHandler = (HandlerRef)self;
    }

    return err;
}

void IOHIDHandler_deinit(struct IOHIDHandler* _Nonnull self)
{
    if ((Handler_GetFlags(self) & O_RDONLY) == O_RDONLY) {
        IOHIDManager_RemoveReader(gIOHIDManager, &self->reader);
    }
}

// Returns events in the order oldest to newest. As many events are returned as
// fit in the provided buffer. Only blocks the caller if no events are queued.
errno_t IOHIDHandler_read(struct IOHIDHandler* _Nonnull self, fd_flags_t slotFlags, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    const fd_flags_t flags = Handler_GetFlags(self);
    const bool isNonBlocking = (slotFlags & O_NONBLOCK) == O_NONBLOCK;
    const nanotime_t* timp = (isNonBlocking) ? &NANOTIME_ZERO : &NANOTIME_INF;
    hid_event_t* pe = buf;
    ssize_t nBytesRead = 0;

    if ((flags & O_RDONLY) == 0) {
        return EBADF;
    }
    if (nBytesToRead < (ssize_t)sizeof(hid_event_t)) {
        // Can't return a partial event. Returning 0 would look like EOF.
        return EINVAL;
    }


    while ((nBytesRead + sizeof(hid_event_t)) <= nBytesToRead) {
        // Only block waiting for the first event. For all other events we do not
        // wait.
        const errno_t e1 = IOHIDManager_GetNextEvent(gIOHIDManager, &self->reader, (pe == buf) ? timp : &NANOTIME_ZERO, pe);

        if (e1 != EOK) {
            // Return with an error if we were not able to read any event data at
            // all and return with the data we were able to read otherwise.
            err = (nBytesRead == 0) ? e1 : EOK;
            break;
        }
        
        nBytesRead += sizeof(hid_event_t);
        pe++;
    }

    *nOutBytesRead = nBytesRead;
    return err;
}

errno_t IOHIDHandler_control(struct IOHIDHandler* _Nonnull self, int cmd, va_list ap, int* _Nonnull pOutResult)
{
    switch (cmd) {
        case HID_CMD_GET_EVENT: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const nanotime_t* timeoutp = va_arg(ap, nanotime_t*);
            hid_event_t* evt = va_arg(ap, hid_event_t*);

            if (timeoutp == NULL || evt == NULL) {
                return EINVAL;
            }

            return IOHIDManager_GetNextEvent(gIOHIDManager, &self->reader, timeoutp, evt);
        }

        case HID_CMD_FLUSH_EVENTS:
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            IOHIDManager_FlushEvents(gIOHIDManager, &self->reader);
            return EOK;
            
        case HID_CMD_KEY_REPEAT_DELAYS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            nanotime_t* initialp = va_arg(ap, nanotime_t*);
            nanotime_t* repeatp = va_arg(ap, nanotime_t*);

            IOHIDManager_GetKeyRepeatDelays(gIOHIDManager, initialp, repeatp);
            return EOK;
        }

        case HID_CMD_SET_KEY_REPEAT_DELAYS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const nanotime_t* initialp = va_arg(ap, nanotime_t*);
            const nanotime_t* repeatp = va_arg(ap, nanotime_t*);

            if (initialp == NULL || repeatp == NULL) {
                return EINVAL;
            }
            return IOHIDManager_SetKeyRepeatDelays(gIOHIDManager, initialp, repeatp);
        }

        case HID_CMD_GET_CURSOR_CONSTRAINTS: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            hid_cursor_constraints_t* constraints = va_arg(ap, hid_cursor_constraints_t*);

            if (constraints == NULL) {
                return EINVAL;
            }
            return IOHIDManager_GetCursorConstraints(gIOHIDManager, constraints);
        }

        case HID_CMD_SET_CURSOR: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const hid_cursor_t* cursor = va_arg(ap, const hid_cursor_t*);

            return IOHIDManager_SetCursor(gIOHIDManager, cursor);
        }

        case HID_CMD_SHOW_CURSOR:
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            IOHIDManager_ShowCursor(gIOHIDManager);
            return EOK;

        case HID_CMD_HIDE_CURSOR:
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            IOHIDManager_HideCursor(gIOHIDManager);
            return EOK;

        case HID_CMD_OBSCURE_CURSOR:
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            IOHIDManager_ObscureCursor(gIOHIDManager);
            return EOK;

        case HID_CMD_SHIELD_CURSOR: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int displayId = va_arg(ap, int);
            const int x = va_arg(ap, int);
            const int y = va_arg(ap, int);
            const int w = va_arg(ap, int);
            const int h = va_arg(ap, int);

            return IOHIDManager_ShieldMouseCursor(gIOHIDManager, displayId, x, y, w, h);
        }

#if __IOGPBUS__ > 0
        case HID_CMD_PORT_COUNT: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            *pOutResult = (int)IOHIDManager_GetPortCount(gIOHIDManager);
            return EOK;
        }

        case HID_CMD_PORT_DEVICE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int port = va_arg(ap, int);
            int* ptype = va_arg(ap, int*);
            did_t* pdid = va_arg(ap, did_t*);

            return IOHIDManager_GetPortDevice(gIOHIDManager, port, ptype, pdid);
        }

        case HID_CMD_SET_PORT_DEVICE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const int port = va_arg(ap, int);
            const int itype = va_arg(ap, int);

            return IOHIDManager_SetPortDevice(gIOHIDManager, port, itype);
        }

        case HID_CMD_PORT_FOR_DEVICE: {
            if (!Handler_HasCommandAccess(self, cmd)) {
                return EBADF;
            }

            const did_t did = va_arg(ap, did_t);
            int* pport = va_arg(ap, int*);

            return IOHIDManager_GetPortForDeviceId(gIOHIDManager, did, pport);
        }
#endif

        default:
            return Handler_Super_Control(IOHIDHandler, cmd, ap, pOutResult);
    }
}

errno_t IOHIDHandler_getEventSource(struct IOHIDHandler* _Nonnull self, evm_change_t* _Nonnull chg, EventSource* _Nullable * _Nonnull pOutSource)
{
    // There is a reader only if we are open for reading
    if ((Handler_GetFlags(self) & O_RDONLY) == 0) {
        return EBADF;
    }
    if ((chg->events & FD_EVT_WRITABLE) != 0 || chg->min_read != 0 || chg->min_write != 0) {
        return EINVAL;
    }

    *pOutSource = &self->reader.source;
    return EOK;
}

bool IOHIDHandler_queryEvents(struct IOHIDHandler* _Nonnull self, const EventRegistration* _Nonnull reg, evm_event_t* _Nonnull evt)
{
    const size_t count = IOHIDManager_GetAvailableEventCount(gIOHIDManager, &self->reader);

    if (count == 0 || (reg->events & FD_EVT_READABLE) == 0) {
        return false;
    }

    evt->events = FD_EVT_READABLE;
    evt->data[0] = (intptr_t)(count * sizeof(hid_event_t));
    return true;
}


class_func_defs(IOHIDHandler, PseudoHandler,
override_func_def(deinit, IOHIDHandler, Object)
override_func_def(read, IOHIDHandler, Handler)
override_func_def(control, IOHIDHandler, Handler)
override_func_def(getEventSource, IOHIDHandler, Handler)
override_func_def(queryEvents, IOHIDHandler, Handler)
);
