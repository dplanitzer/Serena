// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "EventMonitorHandler.h"


errno_t EventMonitorHandler_Create(size_t customCapacity, HandlerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    EventMonitorRef monitor = NULL;
    EventMonitorHandlerRef self = NULL;

    try(EventMonitor_Create(customCapacity, &monitor));
    try(Handler_Create(class(EventMonitorHandler), FD_TYPE_EVENT_MONITOR, 0, (HandlerRef*)&self));
    ((HandlerRef)self)->isPrivate = true;
    self->monitor = monitor;
    monitor = NULL;

catch:
    EventMonitor_Destroy(monitor);
    *pOutSelf = (HandlerRef)self;
    return err;
}

void EventMonitorHandler_deinit(EventMonitorHandlerRef _Nonnull self)
{
    EventMonitor_Destroy(self->monitor);
    self->monitor = NULL;
}

void EventMonitorHandler_shutdown(EventMonitorHandlerRef _Nonnull self)
{
    EventMonitor_Shutdown(self->monitor);
}


class_func_defs(EventMonitorHandler, Handler,
override_func_def(deinit, EventMonitorHandler, Object)
override_func_def(shutdown, EventMonitorHandler, Handler)
);
