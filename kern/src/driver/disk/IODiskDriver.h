// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IODiskDriver_h
#define IODiskDriver_h

#include <driver/IODriver.h>
#include <driver/disk/IODiskDevice.h>
#include <driver/disk/IODiskRequest.h>
#include <kpi/disk.h>


// A disk driver provides read and write access to the data on a disk. This is what
// the disk cache, the boot code and user space use to access a disk. The data on a
// disk is organized in sectors. All sectors are of the same size.
//
// The driver validates requests, translates byte offsets to sector numbers and
// keeps track of the disk that is in the drive. It hands requests over to a disk
// device, which is the provider of the driver. The device controls the hardware and
// executes the requests. A disk device creates its driver.
//
// A sector is identified by its byte offset. This offset and the length of every
// I/O vector must be a multiple of the sector size. A request fails with EINVAL
// otherwise.
//
// Disk Changes
//
// The driver always starts out assuming that a disk change is pending. Opening
// the driver for the first time senses the disk because a new client has never seen
// the previous one. An empty drive may be opened too: all calls that need a disk
// return ENOMEDIUM in this case.
//
// All read, write and format requests fail with EDISKCHANGE after the disk was
// replaced with another one and with ENOMEDIUM after it was removed. This is the case
// until the driver is closed and opened again or until the client that has it open
// calls IODiskDriver_SenseDisk(). This ensures that a client (e.g. a mounted
// filesystem) never accidentally accesses a different disk than the one it started
// out with. Note that ENOMEDIUM doesn't turn into EDISKCHANGE if a new disk is
// inserted later on.
//
// A client that caches disk data must not hand out this data anymore once the
// disk is gone. It can detect this by calling IODiskDriver_CheckDisk() with the id
// of the disk that it started out with (see IODiskDriver_GetDiskInfo()).
final_class(IODiskDriver, IODriver);


// Creates a disk driver for the device 'device'. The driver has to be launched with
// 'device' as its provider.
extern errno_t IODiskDriver_Create(IODiskDeviceRef _Nonnull device, IODiskDriverRef _Nullable * _Nonnull pOutSelf);


// Returns the boot priority of the drive. A value < 0 means that booting is not
// supported. Higher values correspond to a higher boot priority.
extern int IODiskDriver_GetBootPriority(IODiskDriverRef _Nonnull self);


// Submits a request for asynchronous execution. The client has to fill in the
// client section of the request. See IODiskRequest for the rules. Returns an error
// if the request isn't valid or if it can't be executed. The completion isn't
// called in this case:
// - EDISKCHANGE: a disk change is pending
// - ENOMEDIUM: the drive is empty
// - EROFS: write or format request and the disk is write-protected
// - EINVAL: the offset or an I/O vector isn't valid, or the request is too big
// - ENXIO: the request goes past the end of the disk
extern errno_t IODiskDriver_Submit(IODiskDriverRef _Nonnull self, IODiskRequest* _Nonnull req);


// Reads up to 'nBytesToRead' bytes starting at the position '*pOffset' and blocks
// the caller until this is done. Returns EOK and the number of bytes read if at
// least one sector was read and an error otherwise. A read that starts at or past
// the end of the disk returns EOK and 0. '*pOffset' is moved by the number of bytes
// that were read.
extern errno_t IODiskDriver_Read(IODiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull pOutBytesRead);

// Same as read, but for writing. A write that starts at or past the end of the disk
// returns ENXIO.
extern errno_t IODiskDriver_Write(IODiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull pOutBytesWritten);

// Returns the size of the disk in bytes or 0 if there is no disk.
extern off_t IODiskDriver_GetSeekableSize(IODiskDriverRef _Nonnull self);


extern errno_t IODiskDriver_FormatDisk(IODiskDriverRef _Nonnull self, char fillByte);

// Formats the track that starts at '*pOffset' and moves '*pOffset' to the next track.
extern errno_t IODiskDriver_FormatTrack(IODiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, char fillByte);

// Checks which disk is in the drive. This makes a new disk accessible.
extern errno_t IODiskDriver_SenseDisk(IODiskDriverRef _Nonnull self);


// These functions return what the driver knows. They don't wait for ongoing I/O.
extern errno_t IODiskDriver_GetDriveInfo(IODiskDriverRef _Nonnull self, drive_info_t* _Nonnull pOutInfo);
extern errno_t IODiskDriver_GetDiskInfo(IODiskDriverRef _Nonnull self, disk_info_t* _Nonnull pOutInfo);

// Same as IODiskDriver_GetDiskInfo() but for a caller that hasn't opened the driver.
// Returns what the driver knows if some other client has it open. Never senses the
// disk in this case because this would make a new disk available to a client that
// started out with a different one. Senses the disk if nobody has the driver open. An
// open that happens in the meantime waits until this is done.
extern errno_t IODiskDriver_QueryDiskInfo(IODiskDriverRef _Nonnull self, disk_info_t* _Nonnull pOutInfo);

// Returns EOK if the disk with the id 'diskId' is still in the drive. Otherwise
// returns ENOMEDIUM if the drive is empty and EDISKCHANGE if it contains another
// disk. This is a cheap check that doesn't wait for ongoing I/O.
extern errno_t IODiskDriver_CheckDisk(IODiskDriverRef _Nonnull self, uint32_t diskId);


//
// Methods for use by IODiskDevice. See there
//

extern void IODiskDriver_NoteSensedDisk(IODiskDriverRef _Nonnull self, const IOSensedDisk* _Nullable info);
extern void IODiskDriver_NoteDiskReadOnly(IODiskDriverRef _Nonnull self, bool isReadOnly);
extern void IODiskDriver_NoteDiskChanged(IODiskDriverRef _Nonnull self, bool hasDisk);

#endif /* IODiskDriver_h */
