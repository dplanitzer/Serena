// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef ConsoleHandler_h
#define ConsoleHandler_h

#include <stdbool.h>
#include <handler/PseudoHandler.h>


open_class(ConsoleHandler, PseudoHandler,
    bool    hasTakenDisplay;    // true if the display was taken with this descriptor
);
open_class_funcs(ConsoleHandler, PseudoHandler,
);


extern errno_t ConsoleHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler);

#endif /* ConsoleHandler_h */
