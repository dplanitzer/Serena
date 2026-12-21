// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef AmiHIDDisplay_h
#define AmiHIDDisplay_h

#include <driver/hid/IOHIDDisplay.h>


open_class(AmiHIDDisplay, IOHIDDisplay,
);
open_class_funcs(AmiHIDDisplay, IOHIDDisplay,
);

extern errno_t AmiHIDDisplay_Create(AmiHIDDisplayRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiHIDDisplay_h */
