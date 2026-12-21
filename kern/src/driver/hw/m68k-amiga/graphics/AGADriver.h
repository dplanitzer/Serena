// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef AGADriver_h
#define AGADriver_h

#include <driver/IOGraphicsDriver.h>

final_class(AGADriver, IOGraphicsDriver);

extern errno_t AGADriver_Create(AGADriverRef _Nullable * _Nonnull pOutSelf);

#endif /* AGADriver_h */
