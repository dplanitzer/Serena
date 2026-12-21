// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AmiPaddle_h
#define AmiPaddle_h

#include <driver/hid/IOHIDDevice.h>


final_class(AmiPaddle, IOHIDDevice);

extern errno_t AmiPaddle_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiPaddle_h */
