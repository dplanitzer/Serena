// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef IOSynchronousDiskDevice_h
#define IOSynchronousDiskDevice_h

#include <driver/disk/IODiskDevice.h>
#include <ext/queue.h>
#include <kpi/nanotime.h>
#include <sched/cnd.h>
#include <sched/mtx.h>


// A disk device that executes one request after the other with the help of methods
// that block until their work is done. This is the base class for drives where the
// CPU has to control every step of an I/O operation and for virtual disks.
//
// All requests are executed on a vcpu that belongs to the device: the I/O vcpu. All
// methods that a subclass overrides to implement I/O are called on this vcpu. So the
// state of the subclass doesn't need any other protection as long as it is only
// accessed on the I/O vcpu.
//
// Work that has to be done at a certain time, e.g. turning a motor off, is done in
// doTimedWork(). There are no timers.
//
// The I/O vcpu is acquired when the device is started. Stopping the device is
// asynchronous: the I/O vcpu finishes the current request, fails all requests that
// are still in the queue with ENODEV, calls willStop() and then completes the
// termination of the device.
//
// This class breaks up a read/write request into sectors and it translates sector
// numbers into cylinder, head and sector (CHS) addresses.
//
// Disk Sensing
//
// A disk device always starts out assuming that there is no disk in the drive and
// that a disk change is pending. This is true even for a device that manages a fixed
// disk. A subclass must override doSenseDisk(), determine the disk geometry there
// and then call IOSynchronousDiskDevice_NoteSensedDisk().
//
// A method that detects a disk change while it executes a request should just return
// EDISKCHANGE if there is a new disk in the drive and ENOMEDIUM if the drive is
// empty. It must check for a disk change before it does anything that would hide the
// change. E.g. the first step of a seek clears the disk change line of a floppy
// drive. A write to a write-protected disk should return EROFS.
//
// A subclass should call IOSynchronousDiskDevice_NoteDiskChanged() if it detects
// a disk change at any other time, e.g. because it polls the drive.
//
// All still queued and future read/write/format requests fail in both cases until
// the next sense disk request. This class takes care of it. Requests are executed
// in the order in which they were submitted. So all requests that were submitted
// before the sense disk request, and thus were meant for the old disk, fail.
//
// Note that a subclass must call the functions of this class rather than the
// equally named functions of IODiskDevice since this class has to know about the
// disk too.
open_class(IOSynchronousDiskDevice, IODiskDevice,
    mtx_t                       queueLock;          // protects 'requests' and 'isStopping'
    cnd_t                       queueChanged;       // the I/O vcpu waits here for work
    queue_t/*<IODiskRequest>*/  requests;
    bool                        isStopping;

    // The disk that is in the drive. Only accessed on the I/O vcpu
    scnt_t                      sectorsPerTrack;
    size_t                      headsPerCylinder;
    size_t                      sectorsPerCylinder;
    scnt_t                      sectorCount;        // Number of sectors per media
    size_t                      sectorSize;         // Size of a sector in bytes. Usually power-of-2, but may not be
    struct __IOSyncDiskDeviceFlags {
        unsigned int    isChsLinear:1;
        unsigned int    isDiskChangeActive:1;
        unsigned int    hasDisk:1;
        unsigned int    reserved:29;
    }                           flags;
);
open_class_funcs(IOSynchronousDiskDevice, IODiskDevice,

    //
    // The following methods are executed on the I/O vcpu.
    //

    // Does all the work that is due and returns the time at which this method should
    // be called again. The deadline is an absolute time of the monotonic clock. It
    // is NANOTIME_INF if there is nothing left to do. Called before every request
    // and before the I/O vcpu goes to sleep. So it's ok to change a deadline while a
    // request is executed. This method may also be called before the deadline.
    // Override: Optional
    // Default: does nothing and returns NANOTIME_INF
    void (*doTimedWork)(void* _Nonnull self, nanotime_t* _Nonnull pOutDeadline);

    // Called right before the device stops and gives up its I/O vcpu. The provider is
    // still available. No other method is called after this one.
    // Override: Optional
    // Default: does nothing
    void (*willStop)(void* _Nonnull self);


    // Reads the contents of the sector at the disk address 'chs' into the
    // in-memory area 'data' of size 'sectorSize'. Blocks the caller until the
    // read operation has completed. Note that this function will never return a
    // partially read sector. Either it succeeds and the full sector data is
    // returned, or it fails and no sector data is returned.
    // The sector address 'chs' is guaranteed to be a valid address.
    // 'secSize' is the sector size in bytes.
    // Default: returns EIO
    errno_t (*getSector)(void* _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nonnull data, size_t secSize);

    // Called before one or more consecutive sectors of a track are written with
    // putSector(). 'chs' is the address of the first sector and 'count' is the
    // number of sectors that will be written. All sectors are on the same track
    // and all of them will be written unless a putSector() fails.
    // Default: does nothing and returns EOK
    errno_t (*beginTrackWrite)(void* _Nonnull self, const chs_t* _Nonnull chs, scnt_t count);

    // Called after the last putSector() of a track write that was started with
    // beginTrackWrite(). 'chs' is the address that was passed to
    // beginTrackWrite(). A device that can only write whole tracks may collect
    // the sectors in putSector() and write them to the disk here. Must return an
    // error if any sector that was passed to putSector() didn't make it to the
    // disk. Also called if a putSector() has failed after at least one sector
    // was accepted. Not called if beginTrackWrite() has failed.
    // Default: does nothing and returns EOK
    errno_t (*endTrackWrite)(void* _Nonnull self, const chs_t* _Nonnull chs);

    // Writes the contents of 'data' to the sector 'chs'. Always called between
    // beginTrackWrite() and endTrackWrite(). Blocks the caller until the write
    // has completed or until the device has saved a copy of the data that
    // endTrackWrite() will write. The contents of the sector on disk is left
    // in an indeterminate state if the write fails in the middle of the write.
    // The sector may contain a mix of old and new data in this case.
    // The sector address 'chs' is guaranteed to be valid.
    // 'secSize' is the sector size in bytes.
    // The abstract implementation returns EIO.
    // Default: returns EIO
    errno_t (*putSector)(void* _Nonnull self, const chs_t* _Nonnull chs, const uint8_t* _Nonnull data, size_t secSize);


    // Formats the whole disk and fills all sectors with 'fillByte'.
    // Override: Optional
    // Default: returns ENOTSUP
    errno_t (*doFormatDisk)(void* _Nonnull self, char fillByte);

    // Formats the track that starts at 'chs' and fills all its sectors with
    // 'fillByte'. 'secSize' is the sector size in bytes.
    // Override: Optional
    // Default: returns ENOTSUP
    errno_t (*doFormatTrack)(void* _Nonnull self, const chs_t* chs, char fillByte, size_t secSize);


    // Should check whether a disk is in the drive and call
    // IOSynchronousDiskDevice_NoteSensedDisk() with information about the disk
    // or with NULL if the drive is empty. This clears the disk change state. Must
    // not call this function if the disk is still the same and no disk change is
    // pending.
    // Override: Required
    // Default: does nothing
    void (*doSenseDisk)(void* _Nonnull self);
);


//
// Subclassers
//

// Must be called by a subclass in its doSenseDisk() override to indicate whether
// a disk is in the drive or no disk is in the drive. Must be called on the I/O vcpu.
extern void IOSynchronousDiskDevice_NoteSensedDisk(IOSynchronousDiskDeviceRef _Nonnull self, const IOSensedDisk* _Nullable info);

// Must be called by a subclass when it has detected that the disk was removed or
// replaced while it was not executing a request. 'hasDisk' is true if there is a new
// disk in the drive and false if the drive is empty. All requests fail with
// EDISKCHANGE or ENOMEDIUM until the next sense disk request. Must be called on the
// I/O vcpu. Must not be called while executing a request: return an error instead.
extern void IOSynchronousDiskDevice_NoteDiskChanged(IOSynchronousDiskDeviceRef _Nonnull self, bool hasDisk);

// Updates the write-protect status of the disk that is currently in the drive.
// Does not start a new disk id since this is still the same disk. Must be called by
// a subclass in its doSenseDisk() override if the disk is still the same.
#define IOSynchronousDiskDevice_NoteDiskReadOnly(__self, __isReadOnly) \
IODiskDevice_NoteDiskReadOnly((IODiskDeviceRef)(__self), __isReadOnly)

// Returns true if a disk is currently loaded in the drive; false otherwise
#define IOSynchronousDiskDevice_HasDisk(__self) \
((((IOSynchronousDiskDeviceRef)__self)->flags.hasDisk) ? true : false)

// Returns true if a disk change is pending and the base class expects
// that the subclass calls IOSynchronousDiskDevice_NoteSensedDisk() unconditionally even if the
// subclass thinks that the disk loaded state hasn't changed. Eg the subclass thinks
// a disk is loaded and the hardware tells it that a disk is still loaded. This just
// means in this case that the subclass missed the removal of the first disk and
// the insertion of the second disk.
#define IOSynchronousDiskDevice_IsDiskChangePending(__self) \
((((IOSynchronousDiskDeviceRef)__self)->flags.isDiskChangeActive) ? true : false)


#define IOSynchronousDiskDevice_DoTimedWork(__self, __pOutDeadline) \
invoke_n(doTimedWork, IOSynchronousDiskDevice, __self, __pOutDeadline)

#define IOSynchronousDiskDevice_WillStop(__self) \
invoke_0(willStop, IOSynchronousDiskDevice, __self)


#define IOSynchronousDiskDevice_GetSector(__self, __chs, __data, __secSize) \
invoke_n(getSector, IOSynchronousDiskDevice, __self, __chs, __data, __secSize)

#define IOSynchronousDiskDevice_BeginTrackWrite(__self, __chs, __count) \
invoke_n(beginTrackWrite, IOSynchronousDiskDevice, __self, __chs, __count)

#define IOSynchronousDiskDevice_EndTrackWrite(__self, __chs) \
invoke_n(endTrackWrite, IOSynchronousDiskDevice, __self, __chs)

#define IOSynchronousDiskDevice_PutSector(__self, __chs, __data, __secSize) \
invoke_n(putSector, IOSynchronousDiskDevice, __self, __chs, __data, __secSize)


#define IOSynchronousDiskDevice_DoFormatDisk(__self, __fillByte) \
invoke_n(doFormatDisk, IOSynchronousDiskDevice, __self, __fillByte)

#define IOSynchronousDiskDevice_DoFormatTrack(__self, __chs, __fillByte, __secSize) \
invoke_n(doFormatTrack, IOSynchronousDiskDevice, __self, __chs, __fillByte, __secSize)


#define IOSynchronousDiskDevice_DoSenseDisk(__self) \
invoke_0(doSenseDisk, IOSynchronousDiskDevice, __self)


extern void IOSynchronousDiskDevice_LsaToChs(IOSynchronousDiskDeviceRef _Locked _Nonnull self, sno_t lsa, chs_t* _Nonnull chs);
extern sno_t IOSynchronousDiskDevice_ChsToLsa(IOSynchronousDiskDeviceRef _Locked _Nonnull self, const chs_t* _Nonnull chs);


// Creates a disk device instance. This function should be called from the subclass
// constructors. 'driverCats' are the categories of the driver that the device creates.
extern errno_t IOSynchronousDiskDevice_Create(Class* _Nonnull pClass, const iocat_t* _Nonnull driverCats, const drive_info_t* _Nonnull driveInfo, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* IOSynchronousDiskDevice_h */
