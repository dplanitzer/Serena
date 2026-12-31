// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "IOSynchronousDiskDevice.h"
#include <driver/IOLib.h>
#include <ext/math.h>
#include <ext/nanotime.h>


static void _io_loop(IOSynchronousDiskDeviceRef _Nonnull self);


static void _forget_disk(IOSynchronousDiskDeviceRef _Nonnull self)
{
    self->sectorsPerTrack = 0;
    self->headsPerCylinder = 1;
    self->sectorsPerCylinder = 0;
    self->sectorCount = 0;
    self->sectorSize = 0;
    self->flags.isChsLinear = 1;
    self->flags.hasDisk = 0;
}

errno_t IOSynchronousDiskDevice_Create(Class* _Nonnull pClass, const iocat_t* _Nonnull driverCats, const drive_info_t* _Nonnull driveInfo, IODriverRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    IOSynchronousDiskDeviceRef self = NULL;

    try(IODiskDevice_Create(pClass, driverCats, driveInfo, (IODriverRef*)&self));
    mtx_init(&self->queueLock);
    cnd_init(&self->queueChanged);

    // We always start out in "no disk in drive" and "disk change is pending" state
    // until the first sense disk request figures out what the truth really is. Note
    // that this is the case even for rigid/fixed platter disk drives.
    _forget_disk(self);
    self->flags.isDiskChangeActive = 1;

    *pOutSelf = (IODriverRef)self;
    return EOK;

catch:
    *pOutSelf = NULL;
    return err;
}

static void IOSynchronousDiskDevice_deinit(IOSynchronousDiskDeviceRef _Nonnull self)
{
    // The I/O vcpu is gone at this point or it was never acquired
    cnd_deinit(&self->queueChanged);
    mtx_deinit(&self->queueLock);
}

errno_t IOSynchronousDiskDevice_start(IOSynchronousDiskDeviceRef _Nonnull self)
{
    decl_try_err();
    vcpu_t vp;

    // Note that the disk syncer relies on that we run at a higher priority than it
    err = IOAcquireVirtualProcessor((vcpu_func_t)_io_loop, self, VCPU_QOS_URGENT, VCPU_PRI_NORMAL, &vp);
    if (err == EOK) {
        IOResumeVirtualProcessor(vp);
    }

    return err;
}

bool IOSynchronousDiskDevice_stop(IOSynchronousDiskDeviceRef _Nonnull self)
{
    mtx_lock(&self->queueLock);
    self->isStopping = true;
    cnd_signal(&self->queueChanged);
    mtx_unlock(&self->queueLock);

    // The I/O vcpu completes the termination
    return false;
}

void IOSynchronousDiskDevice_willStop(IOSynchronousDiskDeviceRef _Nonnull self)
{
}

void IOSynchronousDiskDevice_doTimedWork(IOSynchronousDiskDeviceRef _Nonnull self, nanotime_t* _Nonnull pOutDeadline)
{
    *pOutDeadline = NANOTIME_INF;
}


void IOSynchronousDiskDevice_NoteSensedDisk(IOSynchronousDiskDeviceRef _Nonnull self, const IOSensedDisk* _Nullable info)
{
    if (info) {
        self->sectorsPerTrack = info->sectorsPerTrack;
        self->headsPerCylinder = info->heads;
        self->sectorsPerCylinder = info->heads * info->sectorsPerTrack;
        self->sectorCount = (scnt_t)info->sectorsPerTrack * (scnt_t)info->heads * (scnt_t)info->cylinders;
        self->sectorSize = info->sectorSize;
        self->flags.isChsLinear = (info->heads == 1 && info->cylinders == 1);
        self->flags.hasDisk = 1;
    }
    else {
        _forget_disk(self);
    }
    self->flags.isDiskChangeActive = 0;

    IODiskDevice_NoteSensedDisk((IODiskDeviceRef)self, info);
}

// Remembers that the disk is gone. 'hasDisk' is true if there's another disk in the
// drive. All requests fail from now on until the next sense disk request. We can
// not rely on the hardware for this: e.g. a floppy drive forgets about the disk
// change once we've looked at it.
static void _lose_disk(IOSynchronousDiskDeviceRef _Nonnull self, bool hasDisk)
{
    if (hasDisk) {
        self->flags.isDiskChangeActive = 1;
    }
    else {
        _forget_disk(self);
        self->flags.isDiskChangeActive = 0;
    }
}

void IOSynchronousDiskDevice_NoteDiskChanged(IOSynchronousDiskDeviceRef _Nonnull self, bool hasDisk)
{
    _lose_disk(self, hasDisk);

    IODiskDevice_NoteDiskChanged((IODiskDeviceRef)self, hasDisk);
}


void IOSynchronousDiskDevice_LsaToChs(IOSynchronousDiskDeviceRef _Locked _Nonnull self, sno_t lsa, chs_t* _Nonnull chs)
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

sno_t IOSynchronousDiskDevice_ChsToLsa(IOSynchronousDiskDeviceRef _Locked _Nonnull self, const chs_t* _Nonnull chs)
{
    if (self->flags.isChsLinear) {
        return chs->s;
    }
    else {
        return (chs->c * (sno_t)self->headsPerCylinder + chs->h) * (sno_t)self->sectorsPerTrack + chs->s;
    }
}


errno_t IOSynchronousDiskDevice_getSector(IOSynchronousDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nonnull data, size_t mbSize)
{
    return EIO;
}

errno_t IOSynchronousDiskDevice_beginTrackWrite(IOSynchronousDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs, scnt_t count)
{
    return EOK;
}

errno_t IOSynchronousDiskDevice_endTrackWrite(IOSynchronousDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs)
{
    return EOK;
}

errno_t IOSynchronousDiskDevice_putSector(IOSynchronousDiskDeviceRef _Nonnull self, const chs_t* _Nonnull chs, const uint8_t* _Nonnull data, size_t mbSize)
{
    return EIO;
}

// Returns an error if the disk that the client wants to access isn't there anymore.
// The driver has already checked this when the request was submitted. However, the
// disk may have been changed while the request was waiting in the queue.
static errno_t _check_disk(IOSynchronousDiskDeviceRef _Nonnull self)
{
    if (self->flags.isDiskChangeActive) {
        return EDISKCHANGE;
    }
    else {
        return (self->flags.hasDisk) ? EOK : ENOMEDIUM;
    }
}

// Reads/writes whole sectors. Consecutive sectors of a write that are on the
// same track are bracketed by beginTrackWrite() and endTrackWrite() and only
// count as transferred once endTrackWrite() has succeeded. Returns the number of
// bytes transferred and the error that stopped the transfer (EOK if no error
// happened). Note that '*pOutLen' bytes were transferred successfully even if the
// error is not EOK.
static errno_t _do_rw(IOSynchronousDiskDeviceRef _Nonnull self, const IODiskRequest* _Nonnull req, ssize_t* _Nonnull pOutLen)
{
    decl_try_err();
    chs_t chs;
    ssize_t rlen = 0;
    sno_t lsa = req->firstSector;
    const bool isRead = (req->type == kIODiskRequest_Read);
    scnt_t nSectorsToWrite = req->sectorCount;  // sectors that still have to be written
    scnt_t nSectorsInTrack = 0;                 // sectors that still have to be written to the current track
    ssize_t trackLen = 0;                       // bytes accepted by putSector() since beginTrackWrite()
    chs_t trackChs;

    for (int i = 0; (i < req->iovcnt) && (err == EOK); i++) {
        const iovec_t* iov = &req->iov[i];
        ssize_t size = iov->iov_len;
        uint8_t* data = iov->iov_base;

        while (size >= self->sectorSize) {
            IOSynchronousDiskDevice_LsaToChs(self, lsa, &chs);

            if (lsa >= self->sectorCount) {
                err = ENXIO;
            }
            else if (isRead) {
                err = IOSynchronousDiskDevice_GetSector(self, &chs, data, self->sectorSize);
                if (err == EOK) {
                    rlen += self->sectorSize;
                }
            }
            else {
                if (nSectorsInTrack == 0) {
                    nSectorsInTrack = __min(self->sectorsPerTrack - chs.s, nSectorsToWrite);
                    trackChs = chs;
                    err = IOSynchronousDiskDevice_BeginTrackWrite(self, &trackChs, nSectorsInTrack);
                }
                if (err == EOK) {
                    err = IOSynchronousDiskDevice_PutSector(self, &chs, data, self->sectorSize);
                }
                if (err == EOK) {
                    trackLen += self->sectorSize;
                    nSectorsToWrite--;
                    nSectorsInTrack--;

                    if (nSectorsInTrack == 0) {
                        err = IOSynchronousDiskDevice_EndTrackWrite(self, &trackChs);
                        if (err == EOK) {
                            rlen += trackLen;
                        }
                        trackLen = 0;
                    }
                }
            }

            if (err != EOK) {
                break;
            }


            data += self->sectorSize;
            size -= self->sectorSize;
            lsa++;
        }
    }


    // A sector in the middle of a track could not be written. Finish the write of
    // the sectors before it
    if (trackLen > 0 && IOSynchronousDiskDevice_EndTrackWrite(self, &trackChs) == EOK) {
        rlen += trackLen;
    }


    *pOutLen = rlen;
    return err;
}


void IOSynchronousDiskDevice_doSenseDisk(IOSynchronousDiskDeviceRef _Nonnull self)
{
}

errno_t IOSynchronousDiskDevice_doFormatDisk(IOSynchronousDiskDeviceRef _Nonnull self, char fillByte)
{
    return ENOTSUP;
}

errno_t IOSynchronousDiskDevice_doFormatTrack(IOSynchronousDiskDeviceRef _Nonnull self, const chs_t* chs, char fillByte, size_t secSize)
{
    return ENOTSUP;
}

static errno_t _do_format_track(IOSynchronousDiskDeviceRef _Nonnull self, const IODiskRequest* _Nonnull req, ssize_t* _Nonnull pOutLen)
{
    decl_try_err();
    chs_t chs;

    if (req->firstSector + self->sectorsPerTrack > self->sectorCount) {
        return ENXIO;
    }

    IOSynchronousDiskDevice_LsaToChs(self, req->firstSector, &chs);
    err = IOSynchronousDiskDevice_DoFormatTrack(self, &chs, req->fillByte, self->sectorSize);
    if (err == EOK) {
        *pOutLen = self->sectorsPerTrack * self->sectorSize;
    }

    return err;
}


//
// MARK: -
// MARK: Request Execution
//

// Removes the first request from the queue and returns it. Returns NULL if the queue
// is empty.
static IODiskRequest* _Nullable _dequeue_request(IOSynchronousDiskDeviceRef _Nonnull _Locked self)
{
    queue_node_t* np = queue_remove_first(&self->requests);

    return (np) ? queue_node_as(np, qe, IODiskRequest) : NULL;
}

static void _execute_request(IOSynchronousDiskDeviceRef _Nonnull self, IODiskRequest* _Nonnull req)
{
    decl_try_err();
    ssize_t rlen = 0;

    if (req->type != kIODiskRequest_SenseDisk) {
        err = _check_disk(self);
    }

    if (err == EOK) {
        switch (req->type) {
            case kIODiskRequest_Read:
            case kIODiskRequest_Write:
                err = _do_rw(self, req, &rlen);
                break;

            case kIODiskRequest_FormatDisk:
                err = IOSynchronousDiskDevice_DoFormatDisk(self, req->fillByte);
                break;

            case kIODiskRequest_FormatTrack:
                err = _do_format_track(self, req, &rlen);
                break;

            case kIODiskRequest_SenseDisk:
                IOSynchronousDiskDevice_DoSenseDisk(self);
                break;

            default:
                err = EINVAL;
                break;
        }
    }


    // The request has detected a disk change. The driver finds out about this from
    // the error
    if (err == EDISKCHANGE || err == ENOMEDIUM) {
        _lose_disk(self, (err == EDISKCHANGE) ? true : false);
    }


    // The request is gone after this
    IODiskRequest_Complete(req, err, rlen);
}

// Runs on the I/O vcpu. Executes the requests one after the other. The queue lock is
// never held while we call a method of the subclass or complete a request.
static void _io_loop(IOSynchronousDiskDeviceRef _Nonnull self)
{
    nanotime_t deadline;

    mtx_lock(&self->queueLock);
    for (;;) {
        // Timed work goes before every request. So a busy queue can't delay it by
        // more than a single request
        mtx_unlock(&self->queueLock);
        IOSynchronousDiskDevice_DoTimedWork(self, &deadline);
        mtx_lock(&self->queueLock);

        if (self->isStopping) {
            break;
        }

        IODiskRequest* req = _dequeue_request(self);
        if (req) {
            mtx_unlock(&self->queueLock);
            _execute_request(self, req);
            mtx_lock(&self->queueLock);
        }
        else {
            (void)cnd_timedwait(&self->queueChanged, &self->queueLock, &deadline);
        }
    }


    // Nobody can submit a request anymore. Fail the ones that are still waiting
    IODiskRequest* req;
    while ((req = _dequeue_request(self)) != NULL) {
        mtx_unlock(&self->queueLock);
        IODiskRequest_Complete(req, ENODEV, 0);
        mtx_lock(&self->queueLock);
    }
    mtx_unlock(&self->queueLock);


    IOSynchronousDiskDevice_WillStop(self);

    // 'self' may be gone after this
    IODriver_TerminationCompleted((IODriverRef)self);
}

errno_t IOSynchronousDiskDevice_submit(IOSynchronousDiskDeviceRef _Nonnull self, IODiskRequest* _Nonnull req)
{
    decl_try_err();

    mtx_lock(&self->queueLock);
    if (!self->isStopping) {
        queue_add_last(&self->requests, &req->qe);
        cnd_signal(&self->queueChanged);
    }
    else {
        err = ENODEV;
    }
    mtx_unlock(&self->queueLock);

    return err;
}


class_func_defs(IOSynchronousDiskDevice, IODiskDevice,
override_func_def(deinit, IOSynchronousDiskDevice, Object)
override_func_def(start, IOSynchronousDiskDevice, IODriver)
override_func_def(stop, IOSynchronousDiskDevice, IODriver)
override_func_def(submit, IOSynchronousDiskDevice, IODiskDevice)
func_def(willStop, IOSynchronousDiskDevice)
func_def(doTimedWork, IOSynchronousDiskDevice)
func_def(getSector, IOSynchronousDiskDevice)
func_def(beginTrackWrite, IOSynchronousDiskDevice)
func_def(endTrackWrite, IOSynchronousDiskDevice)
func_def(putSector, IOSynchronousDiskDevice)
func_def(doFormatDisk, IOSynchronousDiskDevice)
func_def(doFormatTrack, IOSynchronousDiskDevice)
func_def(doSenseDisk, IOSynchronousDiskDevice)
);
