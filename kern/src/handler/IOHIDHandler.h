// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IOHIDHandler_h
#define IOHIDHandler_h

#include <stdarg.h>
#include <driver/hid/IOHIDManager.h>
#include <handler/PseudoHandler.h>


open_class(IOHIDHandler, PseudoHandler,
    hid_reader_t    reader;     // Registered with the HID manager if the handler is open for reading
);
open_class_funcs(IOHIDHandler, PseudoHandler,
);


extern errno_t IOHIDHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler);

#endif /* IOHIDHandler_h */
