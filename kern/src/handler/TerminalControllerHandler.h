// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef TerminalControllerHandler_h
#define TerminalControllerHandler_h

#include <handler/PseudoHandler.h>


// The controller end of a terminal. The handler owns the terminal: creating the
// handler creates a new terminal and the terminal is hung up when the last
// reference to the handler goes away.
open_class(TerminalControllerHandler, PseudoHandler,
    TerminalRef _Nullable   term;
);
open_class_funcs(TerminalControllerHandler, PseudoHandler,
);


// Creates a new terminal and returns its controller end. 'perms', 'uid' and 'gid' are
// the permissions and the owner of the application end. PseudoHandler_GetNode() returns
// the node of the application end.
extern errno_t TerminalControllerHandler_Create(fs_perms_t perms, uid_t uid, gid_t gid, HandlerRef _Nullable * _Nonnull pOutHandler);

#endif /* TerminalControllerHandler_h */
