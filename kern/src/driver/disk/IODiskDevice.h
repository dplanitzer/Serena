// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IODiskDevice_h
#define IODiskDevice_h

#include <driver/IODriver.h>
#include <driver/disk/IODiskRequest.h>
#include <kpi/disk.h>
#include <sched/mtx.h>


// Describes the physical properties of the disk that is currently loaded into
// the drive. The 'sectorSize', 'cylinders', 'heads' and 'sectorsPerTrack' must
// be > 0 and accurately describe the geometry of the disk in the drive. If the
// disk is not formatted then these values should be set to values that the
// FormatTrack() command is supposed to use to properly format the disk.  
typedef struct SensedDisk {
    scnt_t      sectorsPerTrack;
    size_t      heads;
    size_t      cylinders;
    size_t      sectorSize;
    scnt_t      sectorsPerRdwr;
    uint32_t    flags;              // disk flags
} SensedDisk;


// A disk device controls the hardware of a disk drive or implements a virtual
// disk. It is the provider of an IODiskDriver, which is what the rest of the
// system uses to access the disk. Nobody else talks to a disk device.
//
// This class defines how a driver submits a request to a device and what a device
// has to tell about itself. It doesn't define how a device executes requests.
// Whether it queues requests and whether it uses a vcpu is up to the subclass.
//
// A device creates and launches its driver once it has been launched itself. Only
// the driver has I/O categories and only the driver is published in /dev.
//
// The driver opens the device when the driver itself is opened for the first time
// and closes it with the last close. It senses the disk right after it has opened
// the device. So a device doesn't have to do this on its own when it is started.
//
// Disk Sensing
//
// The device is the only one who knows whether there is a disk in the drive. It
// tells the driver about it by calling:
// - IODiskDevice_NoteSensedDisk() when it executes a sense disk request and it
//   has found a new disk or no disk at all
// - IODiskDevice_NoteDiskChanged() when it detects that the disk was changed
// - IODiskDevice_NoteDiskReadOnly() when the write protection has changed
// All these functions must be called from the execution context on which the device
// completes requests and before it completes the request that is affected. This
// guarantees that the client that gets the error sees the new state too. They
// must not be called from an interrupt handler.
//
// The device must fail all read, write and format requests with EDISKCHANGE from
// the time it has detected a disk change until the next sense disk request. This
// ensures that a request that was meant for the old disk never gets executed on the
// new disk.
open_class(IODiskDevice, IODriver,
    mtx_t                       driverLock;             // protects 'driver'
    IODiskDriverRef _Nullable   driver;                 // weak; set while the driver is attached to us
    const iocat_t* _Nonnull     driverCats;             // categories of the driver
    drive_info_t                driveInfo;
    scnt_t                      maxSectorsPerRequest;   // biggest read/write request that the device accepts; 0 means no limit
);
open_class_funcs(IODiskDevice, IODriver,

    // Submits a request for asynchronous execution. See IODiskRequest for the
    // rules. The driver has already validated the request: the disk isn't
    // read-only in case of a write, all sectors exist on the disk that the driver
    // knows about, and I/O vectors consist of whole sectors.
    // Override: Required
    // Default: Returns ENOTSUP
    errno_t (*submit)(void* _Nonnull self, IODiskRequest* _Nonnull req);

    // Returns the boot priority of the drive. A value < 0 means that booting is
    // not supported. Higher values correspond to a higher boot priority.
    // Override: Optional
    // Default: Returns -1
    int (*getBootPriority)(void* _Nonnull self);

    // Returns the description of the devfs entry of the driver. Works the same as
    // IODriver_GetDFSInfo(). The device itself has no devfs entry.
    // Override: Optional
    // Default: Returns ENOTSUP and no devfs entry is created
    errno_t (*getDriverDFSInfo)(void* _Nonnull self, IODFSInfo* _Nonnull info);
);


//
// Methods for use by IODiskDriver
//

#define IODiskDevice_Submit(__self, __req) \
invoke_n(submit, IODiskDevice, __self, __req)

#define IODiskDevice_GetBootPriority(__self) \
invoke_0(getBootPriority, IODiskDevice, __self)

#define IODiskDevice_GetDriverDFSInfo(__self, __info) \
invoke_n(getDriverDFSInfo, IODiskDevice, __self, __info)

#define IODiskDevice_GetDriverCategories(__self) \
((IODiskDeviceRef)(__self))->driverCats

#define IODiskDevice_GetDriveInfo(__self) \
((const drive_info_t*)&((IODiskDeviceRef)(__self))->driveInfo)

#define IODiskDevice_GetMaxSectorsPerRequest(__self) \
((IODiskDeviceRef)(__self))->maxSectorsPerRequest

// Called by the driver when it attaches to or detaches from the device. Does not
// take out a strong reference on the driver.
extern void IODiskDevice_SetDriver(IODiskDeviceRef _Nonnull self, IODiskDriverRef _Nullable driver);


//
// Subclassers
//

// Tells the driver which disk is in the drive. 'info' is NULL if the drive is
// empty. Every call with a disk starts a new disk id. So this function must not be
// called if the disk is still the same.
extern void IODiskDevice_NoteSensedDisk(IODiskDeviceRef _Nonnull self, const SensedDisk* _Nullable info);

// Tells the driver whether the disk that is currently in the drive is write-protected.
extern void IODiskDevice_NoteDiskReadOnly(IODiskDeviceRef _Nonnull self, bool isReadOnly);

// Tells the driver that the disk was replaced with another one.
extern void IODiskDevice_NoteDiskChanged(IODiskDeviceRef _Nonnull self);


// Creates a disk device instance. 'driverCats' are the categories of the driver
// that the device will create. Note that the device stores the provided reference.
extern errno_t IODiskDevice_Create(Class* _Nonnull pClass, const iocat_t* _Nonnull driverCats, const drive_info_t* _Nonnull driveInfo, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* IODiskDevice_h */
