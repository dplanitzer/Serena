// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef InodeHandler_h
#define InodeHandler_h

#include <handler/Handler.h>


open_class(InodeHandler, Handler,
    off_t               offset;
    InodeRef _Nonnull   ino;
);
open_class_funcs(InodeHandler, Handler,
);


// Creates a file object.
extern errno_t InodeHandler_Create(InodeRef _Nonnull pNode, fd_flags_t flags, HandlerRef _Nullable * _Nonnull pOutFile);

// Returns the inode of the handler. The inode stays valid for as long as the
// caller holds a reference to the handler.
#define InodeHandler_GetInode(__self) \
(((InodeHandlerRef)(__self))->ino)

#endif /* InodeHandler_h */
