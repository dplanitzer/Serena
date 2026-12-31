// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef IOROMDiskDevice_h
#define IOROMDiskDevice_h

#include "IOSynchronousDiskDevice.h"


// An IOROMDiskDevice object manages a virtual disk that stores the sectors in
// read-only memory like a physical ROM or EPROM. Note that the disk expects that
// you provide a memory region that holds the pre-initialized disk blocks when you
// create it. You can instruct the ROM disk to take ownership of this memory
// region which means that the IOROMDiskDevice will call free() on the provided
// memory pointer when the IOROMDiskDevice is deallocated.
final_class(IOROMDiskDevice, IOSynchronousDiskDevice);


// Creates a new ROM disk instance with 'sectorCount' sectors of size
// 'sectorSize'. The disk data is provided by the contiguous memory block
// 'pDiskImage' which contains the first 'imageSectorCount' sectors of the disk.
// The sectors past that read as zero. 'imageSectorCount' must be <=
// 'sectorCount'. 'sectorSize' must be a power-of-2. The disk instance takes
// ownership of the provided disk image if 'freeOnClose' is true. This means
// that the IOROMDiskDevice object will call free() on the provided 'pDiskImage'
// when the IOROMDiskDevice instance is deallocated. The IOROMDiskDevice instance
// will do nothing with 'pDiskImage' if 'freeOnClose' is false and the
// IOROMDiskDevice object is deallocated.
// Note that the provided disk image is expected to be initialized with a valid
// file system since there is no way to write to this disk.
extern errno_t IOROMDiskDevice_Create(const char* _Nonnull name, const void* _Nonnull pImage, size_t sectorSize, scnt_t sectorCount, scnt_t imageSectorCount, bool freeOnClose, IOROMDiskDeviceRef _Nullable * _Nonnull pOutSelf);

#endif /* IOROMDiskDevice_h */
