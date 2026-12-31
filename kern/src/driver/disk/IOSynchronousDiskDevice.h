// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef DiskDriver_h
#define DiskDriver_h

#include <diskcache/DiskCache.h>
#include <kdispatch/kdispatch.h>
#include <driver/IODriver.h>
#include <driver/disk/IODiskCommand.h>


// Describes the physical properties of the disk that is currently loaded into
// the drive. The 'sectorSize', 'cylinders', 'heads' and 'sectorsPerTrack' must
// be > 0 and accurately describe the geometry of the disk in the drive. If the
// disk is not formatted then these values should be set to values that the
// FormatTrack() command is supposed to use to properly format the disk.  
typedef struct SensedDisk {
    scnt_t      sectorsPerTrack;
    size_t      heads;
    size_t      cylinders;
    size_t      sectorSize;         // > 0 if a media is loaded; should be the default sector size even if no media is loaded; may be 0
    scnt_t      sectorsPerRdwr;
    uint32_t    flags;              // disk flags
} SensedDisk;


    
// A disk driver manages the data stored on a disk. It provides read and write
// access to the disk data. Data on a disk is organized in sectors. All sectors
// are of the same size. Sectors are addressed with an index in the range
// [0, SectorCount). Note that a disk driver always implements the asynchronous
// and dispatch queue-based driver model.
//
// A disk driver may either directly control a physical mass storage device or
// it may implement a logical mass storage device which delegates the actual data
// storage to another disk driver.
//
// A disk driver operates asynchronously and executes all its I/O operations on
// a (serial) dispatch queue. A subclass may override the createDispatchQueue()
// method to create a queue with different attributes. A synchronous model
// without a dispatch queue is not supported.
//
// Note that beginIO() expects that a sector is identified by a byte offset value.
// This byte offset has to be a multiple of the sector size. The length is also
// expressed in bytes but doesn't have to be a multiple of the sector size. If
// it isn't then a read/write is treated as a short read/write that returns the
// number of bytes actually read/written. This number is always a multiple of the
// sector size. A read/write fails with EINVAL if the offset is negative or not
// a multiple of the sector size or if the length is too short to transfer a
// single sector.
//
// Disk Sensing
//
// A disk driver instance always starts out assuming there is no disk in the
// drive. This is true even for disk drivers that manage a fixed disk. A disk
// driver subclass should kick off the disk sensing from an onStart()
// override and it should eventually call DiskDriver_NoteSensedDisk() with a
// description of the sensed disk.
//
// If a disk is removed from the drive or replaced with a different disk then
// the disk driver should call DiskDriver_NoteDiskChanged() as soon as it detects
// this situation. This will put the disk driver into "disk changed mode". This
// means that all still queued and future disk read/write/format requests will
// fail with a EDISKCHANGE error. The driver remains in disk-changed-mode until
// it is closed and opened again or until the client that has it open calls
// DiskDriver_SenseDisk(). This ensures that a client (e.g. a mounted filesystem)
// never accidentally accesses a different disk than the one it started out with.
// Opening the driver implicitly senses the disk because a new client has never
// seen the previous disk.
//
// The disk driver subclass should check the drive for a disk and determine the
// disk geometry in response to a SenseDisk() call and then call
// DiskDriver_NoteSensedDisk() with the information about the sensed disk. This
// will clear disk-change-mode and queued and future disk read/write/format calls
// will execute on the new disk as expected.
//
// A client that caches disk data must not hand out this data anymore once the
// disk is gone. It can detect this by comparing the id of the disk that it started
// out with (see DiskDriver_GetDiskInfo()) to DiskDriver_GetCurrentDiskId().
open_class(DiskDriver, IODriver,
    kdispatch_t _Nullable       dq;
    drive_info_t                driveInfo;
    scnt_t                      sectorsPerTrack;
    size_t                      headsPerCylinder;
    size_t                      cylindersPerDisk;
    size_t                      sectorsPerCylinder;
    scnt_t                      sectorCount;        // Number of sectors per media. Is blockCount * s2bFactor
    size_t                      sectorSize;         // Size of a sector in bytes. Usually power-of-2, but may not be. If not, then one sector maps to one logical block with 0 padding at the end
    scnt_t                      sectorsPerRdwr;
    uint32_t                    diskFlags;
    uint32_t                    diskId;             // Id of the most recently sensed disk
    uint32_t                    currentDiskId;      // Same as 'diskId' while the sensed disk is in the drive; 0 if the drive is empty or a disk change is pending
    struct __DiskDriverFlags {
        unsigned int    isChsLinear:1;
        unsigned int    isDiskChangeActive:1;
        unsigned int    hasDisk:1;
        unsigned int    reserved:29;
    }                           flags;
);
open_class_funcs(DiskDriver, IODriver,

    // Creates a dispatch queue for the driver. The default implementation creates
    // a serial queue suitable for a disk driver. A subclass may override this
    // method to create a serial queue with different attributes. It must return
    // a queue.
    // Override: Optional
    // Default: create a dispatch queue with priority Normal
    errno_t (*createDispatchQueue)(void* _Nonnull self, kdispatch_t _Nullable * _Nonnull pOutQueue);


    // Returns the boot priority of the drive. A value < 0 means that booting is
    // not supported. Higher values correspond to a higher boot priority.
    int (*getBootPriority)(void* _Nonnull self);

    
    // Reads up to 'nBytesToRead' consecutive bytes from the underlying data
    // source and returns them in 'buf'. The actual amount of bytes read is
    // returned in 'nOutBytesRead' and returns a suitable status. Note that this
    // function will always either read at least one byte and return EOK or it
    // will read no bytes and return some error.
    // Override: Optional
    // Default: Reads whole sectors on the dispatch queue
    errno_t (*read)(void* _Nonnull self, fd_flags_t flags, off_t* _Nonnull pOffset, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead);

    // Writes up to 'nBytesToWrite' bytes from 'buf' to the underlying data source.
    // Override: Optional
    // Default: Writes whole sectors on the dispatch queue
    errno_t (*write)(void* _Nonnull self, fd_flags_t flags, off_t* _Nonnull pOffset, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten);

    // Invoked by seek() to get the size of the seekable space. The maximum
    // position to which a client is allowed to seek is the value returned by
    // this function, minus one.
    // Override: Optional
    // Default: Returns the size of the disk in bytes or 0 if there is no disk
    off_t (*getSeekableSize)(void* _Nonnull self);


    //
    // The following methods are executed on the dispatch queue.
    //

    // Executes a disk request.
    // Default: executes the standard read, write, format, drive info, disk
    // info and sense disk commands
    void (*doCommand)(void* _Nonnull self, IODiskCommand* _Nonnull req);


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
    // beginTrackWrite(). A driver that can only write whole tracks may collect
    // the sectors in putSector() and write them to the disk here. Must return an
    // error if any sector that was passed to putSector() didn't make it to the
    // disk. Also called if a putSector() has failed after at least one sector
    // was accepted. Not called if beginTrackWrite() has failed.
    // Default: does nothing and returns EOK
    errno_t (*endTrackWrite)(void* _Nonnull self, const chs_t* _Nonnull chs);

    // Writes the contents of 'data' to the sector 'chs'. Always called between
    // beginTrackWrite() and endTrackWrite(). Blocks the caller until the write
    // has completed or until the driver has saved a copy of the data that
    // endTrackWrite() will write. The contents of the sector on disk is left
    // in an indeterminate state if the write fails in the middle of the write.
    // The sector may contain a mix of old and new data in this case.
    // The sector address 'chs' is guaranteed to be valid.
    // 'secSize' is the sector size in bytes.
    // The abstract implementation returns EIO.
    // Default: returns EIO
    errno_t (*putSector)(void* _Nonnull self, const chs_t* _Nonnull chs, const uint8_t* _Nonnull data, size_t secSize);


    // Called from doCommand(). Does the actual formatting of a disk. 
    errno_t (*doFormatDisk)(void* _Nonnull self, char fillByte);

    // Called from doCommand(). Does the actual formatting of a track. 
    errno_t (*doFormatTrack)(void* _Nonnull self, const chs_t* chs, char fillByte, size_t secSize);


    // Overrides should check whether a disk is in the drive and call
    // DiskDriver_NoteSensedDisk() with information about the sensed disk if
    // one is in the drive or with NULL if no disk is in the drive. This will
    // clear the disk change state of the disk driver.
    void (*doSenseDisk)(void* _Nonnull self, IOSenseDiskCommand* _Nonnull req);
);


//
// Methods for use by disk driver users.
//

#define DiskDriver_GetBootPriority(__self) \
invoke_0(getBootPriority, DiskDriver, __self)


#define DiskDriver_Read(__self, __flags, __pOffset, __pBuffer, __nBytesToRead, __nOutBytesRead) \
invoke_n(read, DiskDriver, __self, __flags, __pOffset, __pBuffer, __nBytesToRead, __nOutBytesRead)

#define DiskDriver_Write(__self, __flags, __pOffset, __pBuffer, __nBytesToWrite, __nOutBytesWritten) \
invoke_n(write, DiskDriver, __self, __flags, __pOffset, __pBuffer, __nBytesToWrite, __nOutBytesWritten)

#define DiskDriver_GetSeekableSize(__self) \
invoke_0(getSeekableSize, DiskDriver, __self)


// It's the callers responsibility to keep 'iov' and 'completion' alive until the async operation is done
extern errno_t DiskDriver_ReadAsync(DiskDriverRef _Nonnull self, const iovec_t* _Nonnull iov, int iovcnt, off_t offset, const IOCompletion* _Nonnull completion);
extern errno_t DiskDriver_WriteAsync(DiskDriverRef _Nonnull self, const iovec_t* _Nonnull iov, int iovcnt, off_t offset, const IOCompletion* _Nonnull completion);


extern errno_t DiskDriver_FormatDisk(DiskDriverRef _Nonnull self, char fillByte);
extern errno_t DiskDriver_FormatTrack(DiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, char fillByte);

extern errno_t DiskDriver_GetDriveInfo(DiskDriverRef _Nonnull self, drive_info_t* pOutInfo);
extern errno_t DiskDriver_GetDiskInfo(DiskDriverRef _Nonnull self, disk_info_t* pOutInfo);

extern errno_t DiskDriver_SenseDisk(DiskDriverRef _Nonnull self);


//
// Subclassers
//

// Returns the driver's serial dispatch queue.
#define DiskDriver_GetDispatchQueue(__self) \
    ((DiskDriverRef)__self)->dq

#define DiskDriver_CreateDispatchQueue(__self, __pOutQueue) \
invoke_n(createDispatchQueue, DiskDriver, __self, __pOutQueue)


// Must be called by a subclass in its doSenseDisk() override to indicate whether
// a disk is in the drive or no disk is in the drive. Note that a DiskDriver
// assumes that there is no disk loaded into the drive initially. Thus even a
// fixed disk driver must call this function from its doSenseDisk() override
// to indicate that a fixed disk has been "loaded" into the drive. If the user
// removes the disk from the drive then this function must be called with NULL
// as the info argument; otherwise it must be called with a properly filled in
// info record.
extern void DiskDriver_NoteSensedDisk(DiskDriverRef _Nonnull self, const SensedDisk* _Nullable info);

// Updates the write-protect status of the disk that is currently in the drive.
// Does not start a new disk id since this is still the same disk.
extern void DiskDriver_NoteDiskReadOnly(DiskDriverRef _Nonnull self, bool isReadOnly);

// Informs the DiskDriver base class that the subclass has detected that the
// disk that's loaded into the drive has changed/was removed from the drive.
// Calling this function causes the disk driver to go into 'disk-change-mode'.
// It stays in this mode until SenseDisk() is called or the driver is closed and
// opened again.
extern void DiskDriver_NoteDiskChanged(DiskDriverRef _Nonnull self);

// Returns true if a disk is currently loaded in the drive; false otherwise
#define DiskDriver_HasDisk(__self) \
((((DiskDriverRef)__self)->flags.hasDisk) ? true : false)

// Returns true if a disk change is pending and the disk driver base class expects
// that the subclass calls DiskDriver_NoteSensedDisk() unconditionally even if the
// subclass thinks that the disk loaded state hasn't changed. Eg the subclass thinks
// a disk is loaded and the hardware tells it that a disk is still loaded. This just
// means in this case that the subclass missed the removal of the first disk and
// the insertion of the second disk.
#define DiskDriver_IsDiskChangePending(__self) \
((((DiskDriverRef)__self)->flags.isDiskChangeActive) ? true : false)


// Returns the id of the disk that is currently in the drive. Returns 0, which is
// never a valid disk id, if the drive is empty or a disk change is pending. This
// is a cheap check that may be done from any execution context: it doesn't
// involve the dispatch queue and thus it doesn't wait for ongoing disk I/O.
#define DiskDriver_GetCurrentDiskId(__self) \
(((DiskDriverRef)__self)->currentDiskId)


#define DiskDriver_DoCommand(__self, __req) \
invoke_n(doCommand, DiskDriver, __self, __req)


#define DiskDriver_GetSector(__self, __chs, __data, __secSize) \
invoke_n(getSector, DiskDriver, __self, __chs, __data, __secSize)

#define DiskDriver_BeginTrackWrite(__self, __chs, __count) \
invoke_n(beginTrackWrite, DiskDriver, __self, __chs, __count)

#define DiskDriver_EndTrackWrite(__self, __chs) \
invoke_n(endTrackWrite, DiskDriver, __self, __chs)

#define DiskDriver_PutSector(__self, __chs, __data, __secSize) \
invoke_n(putSector, DiskDriver, __self, __chs, __data, __secSize)


#define DiskDriver_DoFormatDisk(__self, __fillByte) \
invoke_n(doFormatDisk, DiskDriver, __self, __fillByte)

#define DiskDriver_DoFormatTrack(__self, __chs, __fillByte, __secSize) \
invoke_n(doFormatTrack, DiskDriver, __self, __chs, __fillByte, __secSize)


#define DiskDriver_DoSenseDisk(__self, __req) \
invoke_n(doSenseDisk, DiskDriver, __self, __req)


extern void DiskDriver_LsaToChs(DiskDriverRef _Locked _Nonnull self, sno_t lsa, chs_t* _Nonnull chs);
extern sno_t DiskDriver_ChsToLsa(DiskDriverRef _Locked _Nonnull self, const chs_t* _Nonnull chs);


// Creates a disk driver instance. This function should be called from DiskDrive
// subclass constructors.
// \param 'options' specifies various behaviors of the disk driver.
extern errno_t DiskDriver_Create(Class* _Nonnull pClass, unsigned options, const iocat_t* _Nonnull cats, const drive_info_t* _Nonnull driveInfo, IODriverRef _Nullable * _Nonnull pOutSelf);

#endif /* DiskDriver_h */
