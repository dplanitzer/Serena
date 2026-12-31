// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AFDDevice_h
#define AFDDevice_h

#include <driver/disk/IOSynchronousDiskDevice.h>

// Stores the state of a single floppy drive.
// Note that:
// - We detect at boot time which drives are actually connected and we create a
//   floppy disk driver instance for each detected drive.
// - disk changes are dynamically detected and handled. We detect a disk change
//   when we detect the drive and when we do I/O operations on the drive
// - loss of disk drive hardware is dynamically detected when we do I/O operations.
//   However, once a drive loss is detected the driver stays in drive lost mode.
//   It does not attempt to re-detect the drive hardware.
extern const char* const kFloppyDrive0Name;


final_class(AFDDevice, IOSynchronousDiskDevice);

extern bool AFDDevice_HasDisk(AFDDeviceRef _Nonnull self);

#endif /* AFDDevice_h */
