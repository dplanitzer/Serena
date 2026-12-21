// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef ZRamDriver_h
#define ZRamDriver_h

#include <driver/IODriver.h>


open_class(ZRamDriver, IODriver,
);
open_class_funcs(ZRamDriver, IODriver,
);


extern errno_t ZRamDriver_Create(IODriverRef _Nullable * _Nonnull pOutSelf);

extern void* _Nonnull ZRamDriver_GetPhysicalBaseAddress(ZRamDriverRef _Nonnull self);
extern size_t ZRamDriver_GetMemorySize(ZRamDriverRef _Nonnull self);

#endif /* ZRamDriver_h */
