// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef EventMonitorHandler_h
#define EventMonitorHandler_h

#include <evm/EventMonitor.h>
#include <handler/Handler.h>


// Connects an event monitor to a descriptor. Owns the monitor. The descriptor is
// private to the process.
open_class(EventMonitorHandler, Handler,
    EventMonitorRef _Nonnull    monitor;
);
open_class_funcs(EventMonitorHandler, Handler,
);


// Creates a new event monitor that is able to queue up to 'customCapacity' custom
// events.
extern errno_t EventMonitorHandler_Create(size_t customCapacity, HandlerRef _Nullable * _Nonnull pOutSelf);

#define EventMonitorHandler_GetMonitor(__self) \
(((EventMonitorHandlerRef)(__self))->monitor)

#endif /* EventMonitorHandler_h */
