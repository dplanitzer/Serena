// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef PipeHandler_h
#define PipeHandler_h

#include <handler/Handler.h>


open_class(PipeHandler, Handler,
    PipeRef _Nonnull    pipe;
);
open_class_funcs(PipeHandler, Handler,
);


extern errno_t PipeHandler_Create(PipeRef _Nonnull pipe, unsigned int mode, HandlerRef _Nullable * _Nonnull pOutSelf);

#endif /* PipeHandler_h */
