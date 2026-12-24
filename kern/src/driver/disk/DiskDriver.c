// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "DiskDriver.h"
#include <ext/math.h>


errno_t DiskDriver_Create(Class* _Nonnull pClass, unsigned options, const iocat_t* _Nonnull cats, const drive_info_t* _Nonnull driveInfo, IODriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    DiskDriverRef self = NULL;

    try(IODriver_Create(pClass, cats, (IODriverRef*)&self));
    try(DiskDriver_CreateDispatchQueue(self, &self->dq));
    self->driveInfo = *driveInfo;

    // A disk driver always starts out in "no disk in drive" and "disk change is
    // pending" state until reset() triggered by onStart() figures out what the
    // truth really is. Whether there's no disk in the drive or there is one and
    // what the geometry of that disk is. Note that this is the case even for
    // rigid/fixed platter disk drives.
    DiskDriver_NoteSensedDisk(self, NULL);
    self->flags.isDiskChangeActive = 1;

    *pOutSelf = (IODriverRef)self;
    return EOK;

catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

static void DiskDriver_deinit(DiskDriverRef _Nonnull self)
{
    if (self->dq) {
        // The queue is still running if the driver was never launched or its
        // launch failed. kdispatch_destroy() fails unless the queue has
        // terminated
        kdispatch_terminate(self->dq, KDISPATCH_TERMINATE_AWAIT_ALL);
        (void)kdispatch_await_termination(self->dq);
        kdispatch_destroy(self->dq);
        self->dq = NULL;
    }
}

errno_t DiskDriver_createDispatchQueue(DiskDriverRef _Nonnull self, kdispatch_t _Nullable * _Nonnull pOutQueue)
{
    kdispatch_attr_t attr = KDISPATCH_ATTR_INIT_SERIAL_URGENT(KDISPATCH_PRI_NORMAL, "disk");

    return kdispatch_create(&attr, pOutQueue);
}

int DiskDriver_getBootPriority(DiskDriverRef _Nonnull self)
{
    return -1;
}

static void _req_trampoline(IODiskCommand* _Nonnull req)
{
    DiskDriver_DoCommand(req->driver, req);
}

// Submits the command 'req' for asynchronous execution. 'req' must have been
// allocated with IODiskCommand_Get(). Takes ownership of 'req': the dispatch
// queue retires it once it has executed and this function puts it back if it
// can not be submitted.
static errno_t DiskDriver_BeginIO(DiskDriverRef _Nonnull self, IODiskCommand* _Nonnull req)
{
    req->u.item.func = (kdispatch_item_func_t)_req_trampoline;
    req->driver = self;

    const errno_t err = kdispatch_item_async(self->dq, 0, (kdispatch_item_t)req);
    if (err != EOK) {
        IODiskCommand_Put(req);
    }

    return err;
}

static errno_t DiskDriver_DoIO(DiskDriverRef _Nonnull self, IODiskCommand* _Nonnull req)
{
    req->u.item.func = (kdispatch_item_func_t)_req_trampoline;
    req->driver = self;

    errno_t err = kdispatch_item_sync(self->dq, (kdispatch_item_t)req);
    if (err == EOK) {
        err = req->status;
    }

    return err;
}

bool DiskDriver_stop(DiskDriverRef _Nonnull _Locked self)
{
    if (self->dq) {
        kdispatch_terminate(self->dq, KDISPATCH_TERMINATE_AWAIT_ALL);
    }

    return true;
}


errno_t DiskDriver_doOpen(DiskDriverRef _Nonnull _Locked self, fd_flags_t flags)
{
    const bool isFirstOpen = !IODriver_DoIsOpen(self);
    const errno_t err = IODriver_Super_DoOpen(DiskDriver, flags);

    if (err == EOK && isFirstOpen) {
        // The new client has never seen the previous disk. So a disk change that
        // happened before this open is of no interest to it. An empty drive may
        // be opened too: all disk related calls return ENOMEDIUM in this case.
        (void)DiskDriver_SenseDisk(self);
    }

    return err;
}


void DiskDriver_NoteSensedDisk(DiskDriverRef _Nonnull self, const SensedDisk* _Nullable info)
{
    if (info) {
        self->sectorsPerTrack = info->sectorsPerTrack;
        self->headsPerCylinder = info->heads;
        self->cylindersPerDisk = info->cylinders;
        self->sectorsPerCylinder = info->heads * info->sectorsPerTrack;
        self->flags.isChsLinear = (info->heads == 1 && info->cylinders == 1);
    
        self->sectorsPerRdwr = info->sectorsPerRdwr;
        self->sectorCount = (scnt_t)info->sectorsPerTrack * (scnt_t)info->heads * (scnt_t)info->cylinders;
        self->sectorSize = info->sectorSize;
    
        self->diskFlags = info->flags;
        self->flags.hasDisk = 1;
        self->flags.isDiskChangeActive = 0;

        self->diskId++;
        if (self->diskId == 0) {
            // wrap around
            self->diskId++;
        }
        self->currentDiskId = self->diskId;
    }
    else {
        self->sectorsPerTrack = 0;
        self->headsPerCylinder = 1;
        self->cylindersPerDisk = 1;
        self->sectorsPerCylinder = 0;
        self->flags.isChsLinear = 1;
    
        self->sectorsPerRdwr = 1;
        self->sectorCount = 0;
        self->sectorSize = 0;
    
        self->diskFlags = DISK_FLAG_READ_ONLY;
        self->flags.hasDisk = 0;
        self->flags.isDiskChangeActive = 0;
        self->currentDiskId = 0;
    }
}

void DiskDriver_NoteDiskReadOnly(DiskDriverRef _Nonnull self, bool isReadOnly)
{
    if (isReadOnly) {
        self->diskFlags |= DISK_FLAG_READ_ONLY;
    }
    else {
        self->diskFlags &= ~DISK_FLAG_READ_ONLY;
    }
}

void DiskDriver_doSenseDisk(DiskDriverRef _Nonnull self, IOSenseDiskCommand* _Nonnull req)
{

}

errno_t DiskDriver_SenseDisk(DiskDriverRef _Nonnull self)
{
    IOSenseDiskCommand cmd;

    IODiskCommand_Init(&cmd, kIODiskCommand_SenseDisk);
    return DiskDriver_DoIO(self, (IODiskCommand*)&cmd);
}

void DiskDriver_NoteDiskChanged(DiskDriverRef _Nonnull self)
{
    self->flags.isDiskChangeActive = 1;
    self->currentDiskId = 0;
}


void DiskDriver_LsaToChs(DiskDriverRef _Locked _Nonnull self, sno_t lsa, chs_t* _Nonnull chs)
{
    if (self->flags.isChsLinear) {
        chs->c = 0;
        chs->h = 0;
        chs->s = lsa;
    }
    else {
        chs->c = lsa / (sno_t)self->sectorsPerCylinder;
        chs->h = (lsa / (sno_t)self->sectorsPerTrack) % (sno_t)self->headsPerCylinder;
        chs->s = lsa % (sno_t)self->sectorsPerTrack;
    }
}

sno_t DiskDriver_ChsToLsa(DiskDriverRef _Locked _Nonnull self, const chs_t* _Nonnull chs)
{
    if (self->flags.isChsLinear) {
        return chs->s;
    }
    else {
        return (chs->c * (sno_t)self->headsPerCylinder + chs->h) * (sno_t)self->sectorsPerTrack + chs->s;
    }
}


errno_t DiskDriver_getSector(DiskDriverRef _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nonnull data, size_t mbSize)
{
    return EIO;
}

errno_t DiskDriver_beginTrackWrite(DiskDriverRef _Nonnull self, const chs_t* _Nonnull chs, scnt_t count)
{
    return EOK;
}

errno_t DiskDriver_endTrackWrite(DiskDriverRef _Nonnull self, const chs_t* _Nonnull chs)
{
    return EOK;
}

errno_t DiskDriver_putSector(DiskDriverRef _Nonnull self, const chs_t* _Nonnull chs, const uint8_t* _Nonnull data, size_t mbSize)
{
    return EIO;
}

// Returns the number of sectors that the given write request will write. Stops
// at the same iovec at which _do_rw() stops.
static scnt_t _count_sectors_to_write(DiskDriverRef _Nonnull self, const IORWCommand* _Nonnull iop)
{
    scnt_t count = 0;

    for (size_t i = 0; i < iop->iovcnt; i++) {
        const ssize_t size = iop->iov[i].iov_len;

        if (size < 0) {
            break;
        }

        count += (scnt_t)size / self->sectorSize;
        if (((scnt_t)size % self->sectorSize) != 0) {
            break;
        }
    }

    return count;
}

// Reads/writes whole sectors. Consecutive sectors of a write that are on the
// same track are bracketed by beginTrackWrite() and endTrackWrite() and only
// count as transferred once endTrackWrite() has succeeded. The byte offset must
// be a multiple of the sector size. A transfer stops early (short read/write) at
// the first iovec whose length is not a multiple of the sector size. The result
// is:
// - synchronous: EOK and the number of bytes transferred if at least one sector
//   was transferred; the error and 0 otherwise. A read at or past the end of
//   the disk returns EOK and 0 (end of file)
// - asynchronous: the number of bytes transferred and the error that stopped
//   the transfer (EOK if no error happened). Note that 'rlen' bytes were
//   transferred successfully even if the error is not EOK
static void _do_rw(DiskDriverRef _Nonnull self, IORWCommand* _Nonnull iop, bool isAsync)
{
    decl_try_err();
    chs_t chs;
    ssize_t rlen = 0;
    sno_t lsa = 0;
    bool isShort = false;
    const bool isRead = (iop->s.type == kIODiskCommand_Read || iop->s.type == kIODiskCommand_ReadAsync);
    const bool isWrite = (iop->s.type == kIODiskCommand_Write || iop->s.type == kIODiskCommand_WriteAsync);
    scnt_t nSectorsToWrite = 0;     // sectors that still have to be written
    scnt_t nSectorsInTrack = 0;     // sectors that still have to be written to the current track
    ssize_t trackLen = 0;           // bytes accepted by putSector() since beginTrackWrite()
    chs_t trackChs;

    // Check the disk state first because the sector size is 0 if there is no disk
    if (self->flags.isDiskChangeActive) {
        err = EDISKCHANGE;
    }
    else if (!self->flags.hasDisk) {
        err = ENOMEDIUM;
    }
    else if (self->sectorSize == 0) {
        err = EIO;
    }
    else if (iop->offset < 0ll || (iop->offset % (off_t)self->sectorSize) != 0ll) {
        err = EINVAL;
    }
    else {
        lsa = iop->offset / (off_t)self->sectorSize;

        // A synchronous read that starts at or past the end of the disk returns
        // end of file (0 bytes and EOK) like a read from a regular file does
        if (iop->s.type == kIODiskCommand_Read && lsa >= self->sectorCount) {
            iop->u.res.err = EOK;
            iop->u.res.rlen = 0;
            return;
        }
        if (isWrite) {
            nSectorsToWrite = _count_sectors_to_write(self, iop);
        }
    }


    for (size_t i = 0; (i < iop->iovcnt) && (err == EOK) && !isShort; i++) {
        const iovec_t* iov = &iop->iov[i];
        ssize_t size = iov->iov_len;
        uint8_t* data = iov->iov_base;

        if (size < 0) {
            err = EINVAL;
            break;
        }
        
        while (size >= self->sectorSize) {
            DiskDriver_LsaToChs(self, lsa, &chs);

            if (lsa >= self->sectorCount) {
                err = ENXIO;
            }
            else if (isRead) {
                err = DiskDriver_GetSector(self, &chs, data, self->sectorSize);
                if (err == EOK) {
                    rlen += self->sectorSize;
                }
            }
            else if (isWrite) {
                if (nSectorsInTrack == 0) {
                    nSectorsInTrack = __min(self->sectorsPerTrack - chs.s, nSectorsToWrite);
                    trackChs = chs;
                    err = DiskDriver_BeginTrackWrite(self, &trackChs, nSectorsInTrack);
                }
                if (err == EOK) {
                    err = DiskDriver_PutSector(self, &chs, data, self->sectorSize);
                }
                if (err == EOK) {
                    trackLen += self->sectorSize;
                    nSectorsToWrite--;
                    nSectorsInTrack--;

                    if (nSectorsInTrack == 0) {
                        err = DiskDriver_EndTrackWrite(self, &trackChs);
                        if (err == EOK) {
                            rlen += trackLen;
                        }
                        trackLen = 0;
                    }
                }
            }
            else {
                err = EIO;
            }

            if (err != EOK) {
                break;
            }
    

            data += self->sectorSize;
            size -= self->sectorSize;
            lsa++;
        }

        if (size > 0) {
            // Not a multiple of the sector size -> short read/write
            isShort = true;
        }
    }


    // A sector in the middle of a track could not be written. Finish the write of
    // the sectors before it
    if (trackLen > 0 && DiskDriver_EndTrackWrite(self, &trackChs) == EOK) {
        rlen += trackLen;
    }


    // A request which is too short to transfer a single sector is invalid
    if (err == EOK && rlen == 0 && isShort) {
        err = EINVAL;
    }

    if (isAsync) {
        iop->u.completion->f(iop->u.completion->ctx, iop->u.completion->arg, err, rlen);
    } else {
        iop->u.res.err = (rlen > 0) ? EOK : err;
        iop->u.res.rlen = rlen;
    }
}


errno_t DiskDriver_doFormatDisk(DiskDriverRef _Nonnull self, char fillByte)
{
    return ENOTSUP;
}

errno_t DiskDriver_doFormatTrack(DiskDriverRef _Nonnull self, const chs_t* chs, char fillByte, size_t secSize)
{
    return ENOTSUP;
}

static void _format_track_async(DiskDriverRef _Nonnull self, IOFormatTrackCommand* _Nonnull req)
{
    decl_try_err();
    sno_t lsa;
    chs_t chs;

    // Check the disk state first because the sector size is 0 if there is no disk
    if (self->flags.isDiskChangeActive) {
        err = EDISKCHANGE;
    }
    else if (!self->flags.hasDisk) {
        err = ENOMEDIUM;
    }
    else if (self->sectorSize == 0 || self->sectorsPerTrack == 0) {
        err = EIO;
    }
    else if (req->offset < 0ll || (req->offset % ((off_t)self->sectorsPerTrack * (off_t)self->sectorSize)) != 0ll) {
        // The offset must point to the first sector of a track
        err = EINVAL;
    }
    else {
        lsa = req->offset / (off_t)self->sectorSize;

        if (lsa + self->sectorsPerTrack > self->sectorCount) {
            err = ENXIO;
        }
        else {
            DiskDriver_LsaToChs(self, lsa, &chs);
            err = DiskDriver_DoFormatTrack(self, &chs, req->fillByte, self->sectorSize);
        }
    }

    if (err == EOK) {
        req->rlen = self->sectorsPerTrack * self->sectorSize;
    }
    req->s.status = err;
}


// Returns information about the disk drive.
static void _get_drive_info_async(DiskDriverRef _Nonnull self, IOGetDriveInfoCommand* _Nonnull req)
{
    *req->ip = self->driveInfo;
    req->s.status = EOK;
}

static void _get_disk_info_async(DiskDriverRef _Nonnull self, IOGetDiskInfoCommand* _Nonnull req)
{
    disk_info_t* p = req->gp;

    if (self->flags.isDiskChangeActive) {
        req->s.status = EDISKCHANGE;
    }
    else if (self->flags.hasDisk) {
        p->heads = self->headsPerCylinder;
        p->cylinders = self->cylindersPerDisk;
        p->sectorsPerTrack = self->sectorsPerTrack;
        p->sectorsPerDisk = self->sectorCount;
        p->sectorSize = self->sectorSize;
        p->sectorsPerRdwr = self->sectorsPerRdwr;
        p->diskId = self->diskId;
        p->flags = self->diskFlags;
        req->s.status = EOK;
    }
    else {
        req->s.status = ENOMEDIUM;
    }
}


void DiskDriver_doCommand(DiskDriverRef _Nonnull self, IODiskCommand* _Nonnull req)
{
    switch (req->type) {
        case kIODiskCommand_Read:
        case kIODiskCommand_Write:
            _do_rw(self, (IORWCommand*)req, false);
            break;

        case kIODiskCommand_ReadAsync:
        case kIODiskCommand_WriteAsync:
            _do_rw(self, (IORWCommand*)req, true);
            break;

        case kIODiskCommand_FormatDisk:
            req->status = DiskDriver_DoFormatDisk(self, ((IOFormatDiskCommand*)req)->fillByte);
            break;

        case kIODiskCommand_FormatTrack:
            _format_track_async(self, (IOFormatTrackCommand*)req);
            break;

        case kIODiskCommand_GetDriveInfo:
            _get_drive_info_async(self, (IOGetDriveInfoCommand*)req);
            break;

        case kIODiskCommand_GetDiskInfo:
            _get_disk_info_async(self, (IOGetDiskInfoCommand*)req);
            break;

        case kIODiskCommand_SenseDisk:
            DiskDriver_DoSenseDisk(self, (IOSenseDiskCommand*)req);
            break;

        default:
            req->status = EINVAL;
            break;
    }
}


errno_t DiskDriver_FormatDisk(DiskDriverRef _Nonnull self, char fillByte)
{
    IOFormatDiskCommand cmd;

    IODiskCommand_Init(&cmd, kIODiskCommand_FormatDisk);
    cmd.fillByte = fillByte;

    return DiskDriver_DoIO(self, (IODiskCommand*)&cmd);
}

errno_t DiskDriver_FormatTrack(DiskDriverRef _Nonnull self, off_t* _Nonnull pOffset, char fillByte)
{
    decl_try_err();
    IOFormatTrackCommand cmd;

    IODiskCommand_Init(&cmd, kIODiskCommand_FormatTrack);
    cmd.offset = *pOffset;
    cmd.fillByte = fillByte;
    cmd.rlen = 0;

    err = DiskDriver_DoIO(self, (IODiskCommand*)&cmd);
    if (err == EOK) {
        *pOffset += cmd.rlen;
    }

    return err;
}

errno_t DiskDriver_GetDriveInfo(DiskDriverRef _Nonnull self, drive_info_t* _Nonnull info)
{
    IOGetDriveInfoCommand cmd;

    IODiskCommand_Init(&cmd, kIODiskCommand_GetDriveInfo);
    cmd.ip = info;

    return DiskDriver_DoIO(self, (IODiskCommand*)&cmd);
}

errno_t DiskDriver_GetDiskInfo(DiskDriverRef _Nonnull self, disk_info_t* _Nonnull info)
{
    IOGetDiskInfoCommand cmd;

    IODiskCommand_Init(&cmd, kIODiskCommand_GetDiskInfo);
    cmd.gp = info;

    return DiskDriver_DoIO(self, (IODiskCommand*)&cmd);
}


//
// MARK: -
// I/O Handler API
//

off_t DiskDriver_getSeekableSize(DiskDriverRef _Nonnull self)
{
    decl_try_err();
    disk_info_t info;
    off_t rng;

    //XXX integrate with new locking model
//    mtx_lock(&self->mtx);
    err = DiskDriver_GetDiskInfo(self, &info);
    if (err == EOK) {
        rng = (off_t)info.sectorsPerDisk * (off_t)info.sectorSize;
    }
    else {
        rng = 0ll;
    }
//    mtx_unlock(&self->mtx);
    return rng;
}

static errno_t _DiskDriver_rdwr(DiskDriverRef _Nonnull self, int type, fd_flags_t flags, off_t* _Nonnull pOffset, void* _Nonnull buf, ssize_t byteCount, ssize_t* _Nonnull pOutByteCount)
{
    decl_try_err();
    IORWCommand p;
    iovec_t iov;

    iov.iov_base = buf;
    iov.iov_len = byteCount;

    IODiskCommand_Init(&p, type);
    p.offset = *pOffset;
    p.iovcnt = 1;
    p.iov = &iov;

    p.u.res.err = EOK;
    p.u.res.rlen = 0;

    // _do_rw() stores the result of a synchronous R/W in 'u.res' and not in
    // the command status
    err = DiskDriver_DoIO(self, (IODiskCommand*)&p);
    if (err == EOK) {
        err = p.u.res.err;
    }

    if (p.u.res.rlen > 0) {
        *pOffset += p.u.res.rlen;
    }

    *pOutByteCount = p.u.res.rlen;
    return err;
}

errno_t DiskDriver_read(DiskDriverRef _Nonnull self, fd_flags_t flags, off_t* _Nonnull pOffset, void* _Nonnull buf, ssize_t nBytesToRead, ssize_t* _Nonnull pOutBytesRead)
{
    return _DiskDriver_rdwr(self, kIODiskCommand_Read, flags, pOffset, buf, nBytesToRead, pOutBytesRead);
}

errno_t DiskDriver_write(DiskDriverRef _Nonnull self, fd_flags_t flags, off_t* _Nonnull pOffset, const void* _Nonnull buf, ssize_t nBytesToWrite, ssize_t* _Nonnull pOutBytesWritten)
{
    return _DiskDriver_rdwr(self, kIODiskCommand_Write, flags, pOffset, buf, nBytesToWrite, pOutBytesWritten);
}


errno_t DiskDriver_ReadAsync(DiskDriverRef _Nonnull self, const iovec_t* _Nonnull iov, int iovcnt, off_t offset, const IOCompletion* _Nonnull completion)
{
    decl_try_err();
    IORWCommand* p;

    err = IODiskCommand_Get(sizeof(IORWCommand), (IODiskCommand**)&p);
    if (err != EOK) {
        return err;
    }

    IODiskCommand_Init(p, kIODiskCommand_ReadAsync);
    p->s.u.item.retireFunc = (kdispatch_retire_func_t)IODiskCommand_Put;
    p->iovcnt = iovcnt;
    p->iov = iov;
    p->offset = offset;
    p->u.completion = completion;

    return DiskDriver_BeginIO(self, (IODiskCommand*)p);
}

errno_t DiskDriver_WriteAsync(DiskDriverRef _Nonnull self, const iovec_t* _Nonnull iov, int iovcnt, off_t offset, const IOCompletion* _Nonnull completion)
{
    decl_try_err();
    IORWCommand* p;

    err = IODiskCommand_Get(sizeof(IORWCommand), (IODiskCommand**)&p);
    if (err != EOK) {
        return err;
    }

    IODiskCommand_Init(p, kIODiskCommand_WriteAsync);
    p->s.u.item.retireFunc = (kdispatch_retire_func_t)IODiskCommand_Put;
    p->iovcnt = iovcnt;
    p->iov = iov;
    p->offset = offset;
    p->u.completion = completion;

    return DiskDriver_BeginIO(self, (IODiskCommand*)p);
}


class_func_defs(DiskDriver, IODriver,
override_func_def(deinit, DiskDriver, Object)
override_func_def(stop, DiskDriver, IODriver)
override_func_def(doOpen, DiskDriver, IODriver)
func_def(createDispatchQueue, DiskDriver)
func_def(getBootPriority, DiskDriver)
func_def(read, DiskDriver)
func_def(write, DiskDriver)
func_def(getSeekableSize, DiskDriver)
func_def(doCommand, DiskDriver)
func_def(getSector, DiskDriver)
func_def(beginTrackWrite, DiskDriver)
func_def(endTrackWrite, DiskDriver)
func_def(putSector, DiskDriver)
func_def(doFormatDisk, DiskDriver)
func_def(doFormatTrack, DiskDriver)
func_def(doSenseDisk, DiskDriver)
);
