// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IOGraphicsHandler_h
#define IOGraphicsHandler_h

#include <stdarg.h>
#include <handler/IODriverHandler.h>


open_class(IOGraphicsHandler, IODriverHandler,
);
open_class_funcs(IOGraphicsHandler, IODriverHandler,
);


extern errno_t IOGraphicsHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler);

#endif /* IOGraphicsHandler_h */
