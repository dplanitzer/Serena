// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef AmiBeamDevice_h
#define AmiBeamDevice_h

#include <driver/hid/IOHIDBeamDevice.h>


open_class(AmiBeamDevice, IOHIDBeamDevice,
);
open_class_funcs(AmiBeamDevice, IOHIDBeamDevice,
);

extern errno_t AmiBeamDevice_Create(AmiBeamDeviceRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiBeamDevice_h */
