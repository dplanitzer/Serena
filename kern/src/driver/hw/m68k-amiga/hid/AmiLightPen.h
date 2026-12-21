// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AmiLightPen_h
#define AmiLightPen_h

#include <driver/hid/IOHIDDevice.h>


final_class(AmiLightPen, IOHIDDevice);

extern errno_t AmiLightPen_Create(int port, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* AmiLightPen_h */
