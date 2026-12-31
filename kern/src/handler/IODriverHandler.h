// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IODriverHandler_h
#define IODriverHandler_h

#include <handler/Handler.h>


// Gives user space access to a driver.
//
// The driver is open as long as the handler exists. The only exception is a handler
// that was opened with O_INFONLY. It just references the driver and it never opens it.
// So it can neither block another client nor does the driver have to know about it.
// The consequences for a subclass are:
// - Handler_HasCommandAccess() only allows information commands
// - the implementation of an information command can not assume that the driver is
//   open. Use Handler_IsInfoOnly() to find out
// - read(), write() and seek() must check the access mode
open_class(IODriverHandler, Handler,
    InodeRef _Nonnull       ino;
    IODriverRef _Nonnull    driver;
);
open_class_funcs(IODriverHandler, Handler,
);

extern errno_t IODriverHandler_Create(Class* _Nonnull pClass, int type, InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler);


//
// Subclassers
//

#define IODriverHandler_GetNode(__self) \
((struct IODriverHandler*)__self)->ino

#define IODriverHandler_GetDriver(__self) \
((void*) ((struct IODriverHandler*)__self)->driver)

#endif /* IODriverHandler_h */
