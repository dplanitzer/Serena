// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "IODiskDriver.h"
#include <kpi/fd.h>
#include <sched/sem.h>


final_class_ivars(IODiskDriver, IODriver,
    IODiskDeviceRef _Nonnull    device;         // strong; same as our provider but stays valid after we've been detached from it

    // Protects everything below. This is a leaf lock: it must not be held while
    // calling the device or a completion. Note that the driver lock can't be used
    // for this because it is held while open() waits for the device to sense the
    // disk
    mtx_t                       stateLock;
    disk_info_t                 diskInfo;       // describes the most recently sensed disk
    bool                        hasDisk;
    bool                        isDiskChangePending;
);


errno_t IODiskDriver_Create(IODiskDeviceRef _Nonnull device, IODiskDriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IODiskDriverRef self = NULL;

    err = IODriver_Create(class(IODiskDriver), IODiskDevice_GetDriverCategories(device), (IODriverRef*)&self);
    if (err == EOK) {
        mtx_init(&self->stateLock);
        self->device = Object_Retain(device);

        // We don't know anything about the disk until the first open senses it
        self->hasDisk = false;
        self->isDiskChangePending = true;
    }

    *pOutSelf = self;
    return err;
}

static void IODiskDriver_deinit(IODiskDriverRef _Nonnull self)
{
    Object_Release(self->device);
    self->device = NULL;
    mtx_deinit(&self->stateLock);
}

errno_t IODiskDriver_attachProvider(IODiskDriverRef _Nonnull self, IODriverRef _Nonnull provider)
{
    const errno_t err = IODriver_Super_AttachProvider(IODiskDriver, provider);

    if (err == EOK) {
        IODiskDevice_SetDriver(self->device, self);
    }
    return err;
}

void IODiskDriver_detachProvider(IODiskDriverRef _Nonnull self, IODriverRef _Nonnull provider)
{
    IODiskDevice_SetDriver(self->device, NULL);
    IODriver_Super_DetachProvider(IODiskDriver, provider);
}

errno_t IODiskDriver_getDFSInfo(IODiskDriverRef _Nonnull self, IODFSInfo* _Nonnull info)
{
    return IODiskDevice_GetDriverDFSInfo(self->device, info);
}

int IODiskDriver_GetBootPriority(IODiskDriverRef _Nonnull self)
{
    return IODiskDevice_GetBootPriority(self->device);
}


errno_t IODiskDriver_doOpen(IODiskDriverRef _Nonnull _Locked self, fd_flags_t flags)
{
    const bool isFirstOpen = !IODriver_DoIsOpen(self);
    errno_t err = IODriver_Super_DoOpen(IODiskDriver, flags);

    if (err == EOK && isFirstOpen) {
        err = IODriver_Open(self->device, flags);

        if (err == EOK) {
            // The new client has never seen the previous disk. So a disk change
            // that happened before this open is of no interest to it. An empty drive
            // may be opened too: all disk related calls return ENOMEDIUM in this
            // case.
            (void)IODiskDriver_SenseDisk(self);
        }
        else {
            IODriver_Super_DoClose(IODiskDriver);
        }
    }

    return err;
}

void IODiskDriver_doClose(IODiskDriverRef _Nonnull _Locked self)
{
    IODriver_Super_DoClose(IODiskDriver);

    if (!IODriver_DoIsOpen(self)) {
        IODriver_Close(self->device);
    }
}


//
// MARK: -
// MARK: Disk State
//

void IODiskDriver_NoteSensedDisk(IODiskDriverRef _Nonnull self, const IOSensedDisk* _Nullable info)
{
    mtx_lock(&self->stateLock);
    if (info) {
        disk_info_t* ip = &self->diskInfo;

        ip->heads = info->heads;
        ip->cylinders = info->cylinders;
        ip->sectorsPerTrack = info->sectorsPerTrack;
        ip->sectorsPerDisk = info->sectorsPerTrack * (scnt_t)info->heads * (scnt_t)info->cylinders;
        ip->sectorsPerRdwr = info->sectorsPerRdwr;
        ip->sectorSize = info->sectorSize;
        ip->flags = info->flags;

        ip->diskId++;
        if (ip->diskId == 0) {
            // wrap around
            ip->diskId++;
        }
        self->hasDisk = true;
    }
    else {
        self->hasDisk = false;
    }
    self->isDiskChangePending = false;
    mtx_unlock(&self->stateLock);
}

void IODiskDriver_NoteDiskReadOnly(IODiskDriverRef _Nonnull self, bool isReadOnly)
{
    mtx_lock(&self->stateLock);
    if (isReadOnly) {
        self->diskInfo.flags |= DISK_FLAG_READ_ONLY;
    }
    else {
        self->diskInfo.flags &= ~DISK_FLAG_READ_ONLY;
    }
    mtx_unlock(&self->stateLock);
}

void IODiskDriver_NoteDiskChanged(IODiskDriverRef _Nonnull self, bool hasDisk)
{
    mtx_lock(&self->stateLock);
    if (hasDisk) {
        self->isDiskChangePending = true;
    }
    else {
        self->hasDisk = false;
        self->isDiskChangePending = false;
    }
    mtx_unlock(&self->stateLock);
}


static errno_t _get_disk_error(IODiskDriverRef _Nonnull _Locked self)
{
    if (self->isDiskChangePending) {
        return EDISKCHANGE;
    }
    else {
        return (self->hasDisk) ? EOK : ENOMEDIUM;
    }
}

errno_t IODiskDriver_CheckDisk(IODiskDriverRef _Nonnull self, uint32_t diskId)
{
    mtx_lock(&self->stateLock);
    errno_t err = _get_disk_error(self);
    if (err == EOK && self->diskInfo.diskId != diskId) {
        err = EDISKCHANGE;
    }
    mtx_unlock(&self->stateLock);

    return err;
}

errno_t IODiskDriver_GetDiskInfo(IODiskDriverRef _Nonnull self, disk_info_t* _Nonnull pOutInfo)
{
    mtx_lock(&self->stateLock);
    const errno_t err = _get_disk_error(self);
    if (err == EOK) {
        *pOutInfo = self->diskInfo;
    }
    mtx_unlock(&self->stateLock);

    return err;
}

errno_t IODiskDriver_QueryDiskInfo(IODiskDriverRef _Nonnull self, disk_info_t* _Nonnull pOutInfo)
{
    decl_try_err();
    IODriverRef super = (IODriverRef)self;

    // The driver lock keeps everyone from opening or closing the driver
    mtx_lock(&super->mtx);
    if (IODriver_DoIsOpen(self)) {
        err = IODiskDriver_GetDiskInfo(self, pOutInfo);
    }
    else {
        err = IODriver_Open(self->device, O_RDONLY);

        if (err == EOK) {
            (void)IODiskDriver_SenseDisk(self);
            err = IODiskDriver_GetDiskInfo(self, pOutInfo);
            IODriver_Close(self->device);
        }
    }
    mtx_unlock(&super->mtx);

    return err;
}

errno_t IODiskDriver_GetDriveInfo(IODiskDriverRef _Nonnull self, drive_info_t* _Nonnull pOutInfo)
{
    // Constant. No need to take a lock
    *pOutInfo = *IODiskDevice_GetDriveInfo(self->device);
    return EOK;
}

off_t IODiskDriver_GetSeekableSize(IODiskDriverRef _Nonnull self)
{
    disk_info_t info;

    if (IODiskDriver_GetDiskInfo(self, &info) == EOK) {
        return (off_t)info.sectorsPerDisk * (off_t)info.sectorSize;
    }
    else {
        return 0ll;
    }
}


//
// MARK: -
// MARK: Requests
//

// Checks whether the disk in the drive can be accessed the way a request of type
// 'type' wants to do it. Returns the description of the disk if this is the case.
static errno_t _check_access(IODiskDriverRef _Nonnull self, int type, disk_info_t* _Nonnull info)
{
    const errno_t err = IODiskDriver_GetDiskInfo(self, info);

    if (err != EOK) {
        return err;
    }
    if (info->sectorSize == 0 || info->sectorsPerTrack == 0) {
        return EIO;
    }
    if (type != kIODiskRequest_Read
        && ((info->flags & DISK_FLAG_READ_ONLY) != 0 || (IODiskDevice_GetDriveInfo(self->device)->flags & DRIVE_FLAG_READ_ONLY) != 0)) {
        return EROFS;
    }

    return EOK;
}

// Validates a read/write request and calculates its sector range.
static errno_t _prepare_rdwr(IODiskDriverRef _Nonnull self, IODiskRequest* _Nonnull req, const disk_info_t* _Nonnull info)
{
    const scnt_t maxCount = IODiskDevice_GetMaxSectorsPerRequest(self->device);
    scnt_t count = 0;

    if (req->offset < 0ll || (req->offset % (off_t)info->sectorSize) != 0ll) {
        return EINVAL;
    }

    for (int i = 0; i < req->iovcnt; i++) {
        const ssize_t len = req->iov[i].iov_len;

        if (len < 0 || ((size_t)len % info->sectorSize) != 0) {
            return EINVAL;
        }
        count += (size_t)len / info->sectorSize;
    }

    // Do the range check in off_t since a sector number is just 32 bit wide
    const off_t firstSector = req->offset / (off_t)info->sectorSize;
    if (firstSector + (off_t)count > (off_t)info->sectorsPerDisk) {
        return ENXIO;
    }
    if (maxCount > 0 && count > maxCount) {
        return EINVAL;
    }

    req->firstSector = (sno_t)firstSector;
    req->sectorCount = count;

    return EOK;
}

// Validates a format track request and calculates its sector range. The offset
// must point to the first sector of a track.
static errno_t _prepare_format_track(IODiskDriverRef _Nonnull self, IODiskRequest* _Nonnull req, const disk_info_t* _Nonnull info)
{
    if (req->offset < 0ll || (req->offset % ((off_t)info->sectorsPerTrack * (off_t)info->sectorSize)) != 0ll) {
        return EINVAL;
    }

    const off_t firstSector = req->offset / (off_t)info->sectorSize;
    if (firstSector + (off_t)info->sectorsPerTrack > (off_t)info->sectorsPerDisk) {
        return ENXIO;
    }

    req->firstSector = (sno_t)firstSector;
    req->sectorCount = info->sectorsPerTrack;

    return EOK;
}

// Called by the device when it is done with a request. Updates our state first so that
// the client already sees the new state when its completion is called.
static void _on_request_done(IODiskRequest* _Nonnull req)
{
    switch (req->err) {
        case EDISKCHANGE:
            IODiskDriver_NoteDiskChanged(req->driver, true);
            break;

        case ENOMEDIUM:
            IODiskDriver_NoteDiskChanged(req->driver, false);
            break;

        case EROFS:
            IODiskDriver_NoteDiskReadOnly(req->driver, true);
            break;

        default:
            break;
    }

    // The request belongs to the client again after this. So don't access it anymore
    req->completion.f(req->completion.ctx, req->completion.arg, req->err, req->rlen);
}

errno_t IODiskDriver_Submit(IODiskDriverRef _Nonnull self, IODiskRequest* _Nonnull req)
{
    decl_try_err();
    disk_info_t info;

    req->done = _on_request_done;
    req->driver = self;
    req->firstSector = 0;
    req->sectorCount = 0;
    req->err = EOK;
    req->rlen = 0;

    if (req->type != kIODiskRequest_SenseDisk) {
        err = _check_access(self, req->type, &info);
        if (err != EOK) {
            return err;
        }
    }

    switch (req->type) {
        case kIODiskRequest_Read:
        case kIODiskRequest_Write:
            err = _prepare_rdwr(self, req, &info);
            break;

        case kIODiskRequest_FormatTrack:
            err = _prepare_format_track(self, req, &info);
            break;

        case kIODiskRequest_FormatDisk:
            req->sectorCount = info.sectorsPerDisk;
            break;

        case kIODiskRequest_SenseDisk:
            break;

        default:
            err = EINVAL;
            break;
    }

    return (err == EOK) ? IODiskDevice_Submit(self->device, req) : err;
}


//
// MARK: -
// MARK: Synchronous Requests
//

struct sync_result {
    sem_t   done;
    errno_t err;
    ssize_t rlen;
};

static void _on_sync_request_done(void* _Nullable ctx, void* _Nullable arg, errno_t err, ssize_t rlen)
{
    struct sync_result* rp = ctx;

    rp->err = err;
    rp->rlen = rlen;
    sem_post(&rp->done);
    // 'rp' and the request are gone now
}

// Submits the request 'req' and waits until it has completed. This wait can not be
// aborted: the device accesses the request and the buffers until then.
static errno_t _do_sync_request(IODiskDriverRef _Nonnull self, IODiskRequest* _Nonnull req, ssize_t* _Nullable pOutLen)
{
    decl_try_err();
    struct sync_result res;

    sem_init(&res.done, 0);
    res.err = EOK;
    res.rlen = 0;

    req->completion.f = _on_sync_request_done;
    req->completion.ctx = &res;
    req->completion.arg = NULL;

    err = IODiskDriver_Submit(self, req);
    if (err == EOK) {
        while (sem_wait(&res.done) != EOK) {
            // Must not return before the request is done
        }
        err = res.err;
    }
    sem_deinit(&res.done);

    if (pOutLen) {
        *pOutLen = res.rlen;
    }
    return err;
}

static errno_t _do_sync_rdwr(IODiskDriverRef _Nonnull self, int type, off_t* _Nonnull pOffset, void* _Nonnull buf, ssize_t byteCount, ssize_t* _Nonnull pOutByteCount)
{
    decl_try_err();
    IODiskRequest req;
    disk_info_t info;
    iovec_t iov;

    *pOutByteCount = 0;

    err = _check_access(self, type, &info);
    if (err != EOK) {
        return err;
    }

    const off_t offset = *pOffset;
    if (offset < 0ll || (offset % (off_t)info.sectorSize) != 0ll
        || byteCount < 0 || ((size_t)byteCount % info.sectorSize) != 0) {
        return EINVAL;
    }
    if (byteCount == 0) {
        return EOK;
    }


    // A read that starts at or past the end of the disk returns end of file (0 bytes
    // and EOK) like a read from a regular file does. A request that crosses the end
    // is shortened
    const off_t diskSize = (off_t)info.sectorsPerDisk * (off_t)info.sectorSize;
    if (offset >= diskSize) {
        return (type == kIODiskRequest_Read) ? EOK : ENXIO;
    }
    if ((off_t)byteCount > diskSize - offset) {
        byteCount = (ssize_t)(diskSize - offset);
    }


    iov.iov_base = buf;
    iov.iov_len = byteCount;

    req.type = type;
    req.iovcnt = 1;
    req.iov = &iov;
    req.offset = offset;
    req.fillByte = 0;

    err = _do_sync_request(self, &req, pOutByteCount);

    if (*pOutByteCount > 0) {
        // Report the error once the client tries to continue
        *pOffset += *pOutByteCount;
        err = EOK;
    }

    return err;
}

errno_t IODiskDriver_Read(IODiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull pOutBytesRead)
{
    return _do_sync_rdwr(self, kIODiskRequest_Read, pOffset, buf, nBytesToRead, pOutBytesRead);
}

errno_t IODiskDriver_Write(IODiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull pOutBytesWritten)
{
    return _do_sync_rdwr(self, kIODiskRequest_Write, pOffset, (void*)buf, nBytesToWrite, pOutBytesWritten);
}

static errno_t _do_sync_control(IODiskDriverRef _Nonnull self, int type, off_t offset, char fillByte, ssize_t* _Nullable pOutLen)
{
    IODiskRequest req;

    req.type = type;
    req.iovcnt = 0;
    req.iov = NULL;
    req.offset = offset;
    req.fillByte = fillByte;

    return _do_sync_request(self, &req, pOutLen);
}

errno_t IODiskDriver_FormatDisk(IODiskDriverRef _Nonnull self, char fillByte)
{
    return _do_sync_control(self, kIODiskRequest_FormatDisk, 0ll, fillByte, NULL);
}

errno_t IODiskDriver_FormatTrack(IODiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, char fillByte)
{
    ssize_t rlen;
    const errno_t err = _do_sync_control(self, kIODiskRequest_FormatTrack, *pOffset, fillByte, &rlen);

    if (err == EOK) {
        *pOffset += rlen;
    }
    return err;
}

errno_t IODiskDriver_SenseDisk(IODiskDriverRef _Nonnull self)
{
    return _do_sync_control(self, kIODiskRequest_SenseDisk, 0ll, 0, NULL);
}


class_func_defs(IODiskDriver, IODriver,
override_func_def(deinit, IODiskDriver, Object)
override_func_def(attachProvider, IODiskDriver, IODriver)
override_func_def(detachProvider, IODiskDriver, IODriver)
override_func_def(getDFSInfo, IODiskDriver, IODriver)
override_func_def(doOpen, IODiskDriver, IODriver)
override_func_def(doClose, IODiskDriver, IODriver)
);
