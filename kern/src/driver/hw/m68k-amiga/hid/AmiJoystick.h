// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AmiJoystick_h
#define AmiJoystick_h

#include <driver/hid/IOHIDDevice.h>


final_class(AmiJoystick, IOHIDDevice);

extern errno_t AmiJoystick_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiJoystick_h */
