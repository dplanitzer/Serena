// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef TerminalHandler_h
#define TerminalHandler_h

#include <handler/PseudoHandler.h>


// The application end of a terminal.
open_class(TerminalHandler, PseudoHandler,
    TerminalRef _Nullable   term;
);
open_class_funcs(TerminalHandler, PseudoHandler,
);


extern errno_t TerminalHandler_Create(InodeRef _Nonnull ip, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutHandler);

#endif /* TerminalHandler_h */
