// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef RamDisk_h
#define RamDisk_h

#include "IOSynchronousDiskDevice.h"


// A RamDisk object manages a virtual disk that stores the disk sectors in RAM.
// Disk sectors are allocated on demand. Sectors are internally organized and
// allocated in the form of 'extents'. The RAM disk user can specify the size
// of a sector, an extent and the disk.
final_class(RamDisk, IOSynchronousDiskDevice);


// Creates a new RAM disk instance with 'sectorCount' sectors of size 'sectorSize'.
// All sectors read as zero. 'sectorSize' must be a power-of-2.
extern errno_t RamDisk_Create(const char* _Nonnull name, size_t sectorSize, scnt_t sectorCount, scnt_t extentSectorCount, RamDiskRef _Nullable * _Nonnull pOutSelf);

// Copies 'sectorCount' sectors from 'image' to the beginning of the disk. Must be
// called before the disk is launched because the I/O vcpu doesn't exist yet at this
// point and thus nobody else can access the disk.
extern errno_t RamDisk_LoadImage(RamDiskRef _Nonnull self, const void* _Nonnull image, scnt_t sectorCount);

#endif /* RamDisk_h */
