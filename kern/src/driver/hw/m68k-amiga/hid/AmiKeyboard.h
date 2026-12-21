// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AmiKeyboard_h
#define AmiKeyboard_h

#include <driver/hid/IOHIDDevice.h>


final_class(AmiKeyboard, IOHIDDevice);

extern errno_t AmiKeyboard_Create(IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiKeyboard_h */
