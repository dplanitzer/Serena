// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AmiMouse_h
#define AmiMouse_h

#include <driver/hid/IOHIDDevice.h>


final_class(AmiMouse, IOHIDDevice);

extern errno_t AmiMouse_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiMouse_h */
