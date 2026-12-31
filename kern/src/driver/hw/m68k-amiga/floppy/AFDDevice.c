// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "AFDDevicePriv.h"
#include <assert.h>
#include <string.h>
#include <driver/IOLib.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <hal/clock.h>
#include <handler/IODiskHandler.h>
#include <kern/kalloc.h>
#include <kern/log.h>
#include <sched/vcpu.h>
#include "mfm.h"

IOCATS_DEF(g_cats, IODISK_FLOPPY);


// Allocates a floppy disk object. The object is set up to manage the physical
// floppy drive 'drive'.
errno_t AFDDevice_Create(int drive, DriveState ds, const DriveParams* _Nonnull params, AFDDeviceRef _Nullable * _Nonnull pOutDisk)
{
    decl_try_err();
    AFDDeviceRef self;
    drive_info_t dinf;

    dinf.platter = (params->driveType == kDriveType_5_25) ? DISK_DIAM_5_25 : DISK_DIAM_3_5;
    dinf.flags = 0;
    try(IOSynchronousDiskDevice_Create(class(AFDDevice), g_cats, &dinf, (IODriverRef*)&self));

    self->drive = drive;
    self->driveState = ds;
    self->params = params;

    self->head = -1;
    self->cylinder = -1;
    self->readErrorCount = 0;

    self->flags.motorState = kMotor_Off;
    self->flags.wasMostRecentSeekInward = 0;
    self->flags.shouldResetDiskChangeStepInward = 0;
    self->flags.isOnline = 0;

    self->motorOffTime = NANOTIME_INF;
    self->diskCheckTime = NANOTIME_INF;

catch:
    *pOutDisk = self;
    return err;
}

static void AFDDevice_deinit(AFDDeviceRef _Nonnull self)
{
    // Note that we're detached from our provider (the floppy bus) at this point.
    // So we must not touch the drive hardware anymore.
    kfree(self->trackBuffer);
    self->trackBuffer = NULL;
}

void AFDDevice_willStop(AFDDeviceRef _Nonnull self)
{
    AFDDevice_MotorOff(self);
}

int AFDDevice_getBootPriority(AFDDeviceRef _Nonnull self)
{
    return 1000 - self->drive;
}

// Sets the drive parameters and grows the track buffer if it is too small for a
// track of the new disk geometry. The buffer never shrinks. The current drive
// parameters and buffer stay in place if an error occurs.
static errno_t AFDDevice_SetParams(AFDDeviceRef _Nonnull self, const DriveParams* _Nonnull params)
{
    decl_try_err();
    const int16_t readWordCount = DMA_BYTE_SIZE(params) / 2;
    const int16_t writeWordCount = readWordCount + ADF_MFM_SYNC_SIZE/2; /* +2 for the 3bit loss on write DMA bug*/
    uint16_t* trackBuffer = NULL;

    if (params->sectorsPerTrack > self->bufferedSectorsPerTrack) {
        try(kalloc_options(sizeof(uint16_t) * writeWordCount, KALLOC_OPTION_UNIFIED, (void**) &trackBuffer));

        kfree(self->trackBuffer);
        self->trackBuffer = trackBuffer;
        self->bufferedSectorsPerTrack = params->sectorsPerTrack;
    }

    self->params = params;
    self->sectorsPerTrack = params->sectorsPerTrack;
    self->dmaReadWordCount = readWordCount;
    self->dmaWriteWordCount = writeWordCount;
    self->tbTrackNo = -1;

    return EOK;

catch:
    return err;
}

// Figures out whether the disk in the drive is a DD or a HD disk and updates the
// drive parameters accordingly.
static errno_t AFDDevice_DetectDensity(AFDDeviceRef _Nonnull self)
{
    // Only 3.5" drives support HD disks
    if (self->params->driveType == kDriveType_5_25) {
        return EOK;
    }


    // Reading the drive ID turns the drive motor off. Turn it off ourselves first
    // so that our motor state stays in sync with the hardware
    AFDDevice_MotorOff(self);

    const DriveParams* params = AFDBus_GetDriveParams(IODriver_GetProvider(self), self->drive, &self->driveState);
    if (params != &kDriveParams_3_5_HD) {
        params = &kDriveParams_3_5_DD;
    }

    return (params != self->params) ? AFDDevice_SetParams(self, params) : EOK;
}

// Figures out which disk is in the drive. 'isReset' is true if the drive was just
// reset. We don't know whether the disk is still the same in this case because the
// search for track 0 may have cleared the disk change line of the drive.
static void _AFDDevice_doSenseDisk(AFDDeviceRef _Nonnull self, bool isReset)
{
    const bool isChangePending = isReset || IOSynchronousDiskDevice_IsDiskChangePending(self);
    bool hasPhysDiskChange = false;

    self->tbTrackNo = -1;


    const uint8_t curStatus = AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState);
    if ((curStatus & kDriveStatus_DiskChanged) != 0) {
        AFDDevice_ResetDriveDiskChange(self);
        hasPhysDiskChange = true;
    }
    else if (!isChangePending && IOSynchronousDiskDevice_HasDisk(self)) {
        // Same disk, but an emulator can change the write protection of a disk
        // without ejecting it
        IOSynchronousDiskDevice_NoteDiskReadOnly((IOSynchronousDiskDeviceRef)self, ((curStatus & kDriveStatus_IsReadOnly) == kDriveStatus_IsReadOnly) ? true : false);
    }


    if (hasPhysDiskChange || isChangePending) {
        const uint8_t status = AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState);
        const unsigned int hasDisk = ((status & kDriveStatus_DiskChanged) == 0) ? 1 : 0;

        // Find track 0 again before we use the new disk. The drive may have been
        // disconnected and reconnected in the meantime and it then missed all the
        // steps that we did while it was gone. Note that a disconnected drive
        // looks like a drive with a disk in it because it doesn't assert the disk
        // change line. We won't find track 0 in this case.
        if (hasDisk && AFDDevice_SeekToTrack_0(self) != EOK) {
            AFDDevice_OnHardwareLost(self);
            return;
        }

        // Treat the drive as empty if there's not enough memory for the buffers
        // that a HD disk needs. We can't access the disk in this case
        if (hasDisk && AFDDevice_DetectDensity(self) == EOK) {
            IOSensedDisk info;
    
            info.flags = DISK_FLAG_REMOVABLE;
            if ((status & kDriveStatus_IsReadOnly) == kDriveStatus_IsReadOnly) {
                info.flags |= DISK_FLAG_READ_ONLY;
            }
            info.sectorSize = ADF_SECTOR_DATA_SIZE;
            info.heads = ADF_HEADS_PER_CYL;
            info.cylinders = self->params->cylinders;
            info.sectorsPerTrack = self->sectorsPerTrack;
            info.sectorsPerRdwr = self->sectorsPerTrack;
            IOSynchronousDiskDevice_NoteSensedDisk((IOSynchronousDiskDeviceRef)self, &info);
        }
        else {
            IOSynchronousDiskDevice_NoteSensedDisk((IOSynchronousDiskDeviceRef)self, NULL);
        }
    }
}

void AFDDevice_doSenseDisk(AFDDeviceRef _Nonnull self)
{
    // A drive starts out offline and is reset by the first sense. Also give a drive
    // that went offline later another chance. It may have been connected in the
    // meantime. We don't know what state the drive is in, so turn its motor off
    // first.
    if (!self->flags.isOnline) {
        self->driveState = AFDBus_ResetDrive(IODriver_GetProvider(self), self->drive);
        AFDDevice_Reset(self);
        return;
    }

    _AFDDevice_doSenseDisk(self, false);
}

// Sets '*pOutTime' to the current time plus 'ms' milliseconds
static void _time_after_ms(nanotime_t* _Nonnull pOutTime, mseconds_t ms)
{
    nanotime_t now, dly;

    clock_gettime(g_mono_clock, &now);
    nanotime_from_ms(&dly, ms);
    nanotime_add(pOutTime, &now, &dly);
}

// Returns true if we have to check regularly whether the disk was changed. This is
// only necessary while somebody is using the drive and there's a disk that can be
// removed. A new disk can't be used without sensing it first and this finds the disk
// on its own. So there's no point in checking an empty drive or a drive for which a
// disk change is already pending.
static bool AFDDevice_NeedsDiskCheck(AFDDeviceRef _Nonnull self)
{
    return self->flags.isOnline
        && IOSynchronousDiskDevice_HasDisk(self)
        && !IOSynchronousDiskDevice_IsDiskChangePending(self)
        && IODriver_IsOpen(self);
}

void AFDDevice_doTimedWork(AFDDeviceRef _Nonnull self, nanotime_t* _Nonnull pOutDeadline)
{
    nanotime_t now;

    clock_gettime(g_mono_clock, &now);

    if (nanotime_le(&self->motorOffTime, &now)) {
        AFDDevice_MotorOff(self);
    }


    // We are called after every request. So this picks up that the drive was opened
    // because an open always senses the disk. A close doesn't wake us up. We notice
    // it when the next check is due
    bool needsCheck = AFDDevice_NeedsDiskCheck(self);
    bool doSchedule = nanotime_eq(&self->diskCheckTime, &NANOTIME_INF);

    if (needsCheck && nanotime_le(&self->diskCheckTime, &now)) {
        AFDDevice_CheckDiskChange(self);
        needsCheck = AFDDevice_NeedsDiskCheck(self);
        doSchedule = true;
    }

    if (!needsCheck) {
        self->diskCheckTime = NANOTIME_INF;
    }
    else if (doSchedule) {
        _time_after_ms(&self->diskCheckTime, 800);
    }


    *pOutDeadline = nanotime_lt(&self->motorOffTime, &self->diskCheckTime) ? self->motorOffTime : self->diskCheckTime;
}

static void AFDDevice_Reset(AFDDeviceRef _Nonnull self)
{
    decl_try_err();

    self->tbTrackNo = -1;
    self->head = -1;
    self->cylinder = -1;

    // The drive stays offline if we can't allocate its buffers
    err = AFDDevice_SetParams(self, self->params);


    // Move the head to track 0 so that we know where the head is and figure out
    // whether we're actually able to talk to the hardware successfully.
    if (err == EOK) {
        err = AFDDevice_SeekToTrack_0(self);
    }
    if (err == EOK) {
        self->flags.isOnline = 1;
        _AFDDevice_doSenseDisk(self, true);
    }
    else {
        self->flags.isOnline = 0;
        AFDDevice_OnHardwareLost(self);
    }
}

errno_t AFDDevice_getDriverDFSInfo(AFDDeviceRef _Nonnull self, IODFSInfo* _Nonnull info)
{
    info->name[0] = 'f';
    info->name[1] = 'd';
    info->name[2] = '0' + self->drive;
    info->name[3] = '\0';

    info->func = IODiskHandler_Create;
    info->uid = UID_ROOT;
    info->gid = GID_ROOT;
    info->perms = fs_perms_from_octal(0666);

    return EOK;
}

// Called when we've detected a loss of the drive hardware
static void AFDDevice_OnHardwareLost(AFDDeviceRef _Nonnull self)
{
    AFDDevice_MotorOff(self);
    self->tbTrackNo = -1;
    IOSynchronousDiskDevice_NoteSensedDisk((IOSynchronousDiskDeviceRef)self, NULL);
    self->flags.isOnline = 0;
}

// Checks whether the disk was removed or replaced since the last access
static void AFDDevice_CheckDiskChange(AFDDeviceRef _Nonnull self)
{
    if ((AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState) & kDriveStatus_DiskChanged) != 0) {
        AFDDevice_ResetDriveDiskChange(self);

        const uint8_t status = AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState);
        const bool hasDisk = ((status & kDriveStatus_DiskChanged) == 0) ? true : false;

        IOSynchronousDiskDevice_NoteDiskChanged((IOSynchronousDiskDeviceRef)self, hasDisk);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Motor Control
////////////////////////////////////////////////////////////////////////////////

// Turns the drive motor off.
static void AFDDevice_MotorOff(AFDDeviceRef _Nonnull self)
{
    // Note: may be called if the motor went off on us without our doing. We call
    // this function in this case to resync out software state with the hardware
    // state.
    if (self->flags.isOnline) {
        AFDBus_SetMotor(IODriver_GetProvider(self), &self->driveState, false);
    }
    self->flags.motorState = kMotor_Off;
    self->motorOffTime = NANOTIME_INF;
}

// Turns the drive motor on and makes sure that it is turned off 4 seconds after the
// last call of this function.
static void AFDDevice_MotorOn(AFDDeviceRef _Nonnull self)
{
    if (self->flags.motorState == kMotor_Off) {
        AFDBus_SetMotor(IODriver_GetProvider(self), &self->driveState, true);
        self->flags.motorState = kMotor_SpinningUp;
    }

    _time_after_ms(&self->motorOffTime, 4000);
}

// Waits until the drive is ready (motor is spinning at full speed). This function
// waits for at most 500ms for the disk to become ready.
// Returns EOK if the drive is ready or the wait timed out; EDISKCHANGE if the
// disk was changed and EIO if the motor is off.
static errno_t AFDDevice_WaitForDiskReady(AFDDeviceRef _Nonnull self)
{
    if (self->flags.motorState == kMotor_AtTargetSpeed) {
        return EOK;
    }
    else if (self->flags.motorState == kMotor_SpinningUp) {
        // Waits for at most 500ms for the motor to reach its target speed

        for (int i = 0; i < 50; i++) {
            const uint8_t status = AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState);

            if ((status & kDriveStatus_DiskChanged) == kDriveStatus_DiskChanged) {
                return EDISKCHANGE;
            }
            if ((status & kDriveStatus_DiskReady) == kDriveStatus_DiskReady) {
                self->flags.motorState = kMotor_AtTargetSpeed;
                return EOK;
            }

            IOSleep(10);
        }

        // Timed out. Some drives (e.g. the ESCOM A1200 drive) never assert RDY.
        // 500ms is enough for any drive to reach its target speed, so assume
        // that the motor is at speed now. A missing disk is detected through
        // the disk change line and a failed read through the sector checksums.
        self->flags.motorState = kMotor_AtTargetSpeed;
        return EOK;
    }
    else {
        return EIO;
    }
}


////////////////////////////////////////////////////////////////////////////////
// Seeking & Head Selection
////////////////////////////////////////////////////////////////////////////////

// Seeks to track #0 and selects head #0. Returns ETIMEDOUT if the seek failed
// because there's probably no drive connected.
static errno_t AFDDevice_SeekToTrack_0(AFDDeviceRef _Nonnull self)
{
    int steps = 0;

    // Wait 18 ms if we have to reverse the seek direction
    // Wait 2 ms if there was a write previously and we have to change the head
    // Since this is about resetting the drive we can't assume that we know whether
    // we have to wait 18ms or 2ms. So just wait for 18ms to be safe.
    IOSleep(18);
    
    while (true) {
        const uint8_t status = AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState);

        if ((status & kDriveStatus_AtTrack0) == kDriveStatus_AtTrack0) {
            break;
        }

        AFDBus_StepHead(IODriver_GetProvider(self), self->driveState, -1);
        
        // A drive may have its head parked a few cylinders beyond the last
        // regular cylinder (up to 83 on many drives)
        steps++;
        if (steps > 85) {
            return ETIMEDOUT;
        }

        IOSleep(3);
    }
    AFDBus_SelectHead(IODriver_GetProvider(self), &self->driveState, 0);
    
    // Head settle time (includes the 100us settle time for the head select)
    IOSleep(15);
    
    self->head = 0;
    self->cylinder = 0;
    self->flags.wasMostRecentSeekInward = 0;

    return EOK;
}

// Seeks to the specified cylinder and selects the specified drive head.
// (0: outermost, 79: innermost, +: inward, -: outward).
static void AFDDevice_SeekTo(AFDDeviceRef _Nonnull self, int cylinder, int head)
{
    const int diff = cylinder - self->cylinder;
    const int cur_dir = (diff >= 0) ? 1 : -1;
    const int last_dir = (self->flags.wasMostRecentSeekInward) ? 1 : -1;
    const int nSteps = __abs(diff);
    const bool change_side = (self->head != head);
    
    // Wait 18 ms if we have to reverse the seek direction
    // Wait 2 ms if there was a write previously and we have to change the head
    const int seek_pre_wait_ms = (nSteps > 0 && cur_dir != last_dir) ? 18 : 0;
    const int side_pre_wait_ms = 2;
    const int pre_wait_ms = __max(seek_pre_wait_ms, side_pre_wait_ms);
    
    if (pre_wait_ms > 0) {
        IOSleep(pre_wait_ms);
    }
    
    
    // Seek if necessary
    if (nSteps > 0) {
        for (int i = nSteps; i > 0; i--) {
            AFDBus_StepHead(IODriver_GetProvider(self), self->driveState, cur_dir);     
            
            self->cylinder += cur_dir;
            
            if (cur_dir >= 0) {
                self->flags.wasMostRecentSeekInward = 1;
            } else {
                self->flags.wasMostRecentSeekInward = 0;
            }
            
            IOSleep(3);
        }
    }
    
    // Switch heads if necessary
    if (change_side) {
        AFDBus_SelectHead(IODriver_GetProvider(self), &self->driveState, head);
        self->head = head;
    }
    

    if (nSteps > 0) {
        // Seek settle time: 15ms.
        // We add 1ms in case we switched heads too.
        IOSleep(15 + 1);
    }
    else if (change_side) {
        // Head select settle time: 100us
        IODelay(100);
    }
}

static void AFDDevice_ResetDriveDiskChange(AFDDeviceRef _Nonnull self)
{
    // We have to step the disk head to trigger a reset of the disk change bit.
    // We do this in a smart way in the sense that we step back and forth while
    // maintaining the general location of the disk head. Ie disk head is at
    // cylinder 3 and there's no disk in the drive. We step 4, 3, 4, 3... until
    // a disk is inserted.
    int c = (self->flags.shouldResetDiskChangeStepInward) ? self->cylinder + 1 : self->cylinder - 1;

    if (c > self->params->cylinders - 1) {
        c = self->cylinder - 1;
        self->flags.shouldResetDiskChangeStepInward = 0;
    }
    else if (c < 0) {
        c = 1;
        self->flags.shouldResetDiskChangeStepInward = 1;
    }

    AFDDevice_SeekTo(self, c, self->head);
    self->flags.shouldResetDiskChangeStepInward = !self->flags.shouldResetDiskChangeStepInward;
}


////////////////////////////////////////////////////////////////////////////////
// Disk I/O
////////////////////////////////////////////////////////////////////////////////

// Invoked at the beginning of a disk read/write operation to prepare the drive
// state. Ie turn motor on, seek, switch disk head, detect drive status, etc. 
static errno_t AFDDevice_PrepareIO(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs)
{
    decl_try_err();

    // Make sure we still got the drive hardware
    if (!self->flags.isOnline) {
        return ENODEV;
    }


    // Make sure that the disk hasn't changed on us. We have to do this before we
    // seek because the first step clears the disk change line if there's already
    // a new disk in the drive. We would then read from or write to the wrong disk
    if ((AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState) & kDriveStatus_DiskChanged) != 0) {
        return EDISKCHANGE;
    }


    // Make sure that the motor is turned on
    AFDDevice_MotorOn(self);


    // Seek to the required cylinder and select the required head
    if (self->cylinder != chs->c || self->head != chs->h) {
        AFDDevice_SeekTo(self, chs->c, chs->h);
    }


    // Wait until the motor has reached its target speed
    if (err == EOK) {
        err = AFDDevice_WaitForDiskReady(self);
    }

    return err;
}

// Invoked to do the actual read/write operation. Also validates that the disk
// hasn't been yanked out of the drive or changed on us while doing the I/O.
// Expects that the track buffer is properly prepared for the I/O.
static errno_t AFDDevice_DoSyncIO(AFDDeviceRef _Nonnull self, bool bWrite)
{
    uint16_t precomp;
    int16_t nWords;

    if (bWrite) {
        if (self->cylinder <= self->params->precomp_00) {
            precomp = kPrecompensation_0ns;
        }
        else if (self->cylinder <= self->params->precomp_01) {
            precomp = kPrecompensation_140ns;
        }
        else if (self->cylinder <= self->params->precomp_10) {
            precomp = kPrecompensation_280ns;
        }
        else {
            precomp = kPrecompensation_560ns;
        }
        nWords = self->dmaWriteWordCount;
    }
    else {
        precomp = kPrecompensation_0ns;
        nWords = self->dmaReadWordCount;
    }

    return AFDBus_Dma(IODriver_GetProvider(self), self->driveState, precomp, self->trackBuffer, nWords, bWrite);
}

// Invoked at the end of a disk I/O operation. Potentially translates the provided
// internal error code to an external one. Figures out whether the drive is empty
// or has a new disk in it after a disk change. Our superclass and the disk driver
// learn about a disk change and the write protection from the returned error.
static errno_t AFDDevice_FinalizeIO(AFDDeviceRef _Nonnull self, errno_t err)
{
    // Drop the track buffer on any error. A failed write leaves data in the
    // track buffer that never made it to the disk, a failed read leaves it
    // incomplete, and a disk change makes it stale. The next access
    // re-reads the track from the disk.
    if (err != EOK) {
        self->tbTrackNo = -1;
    }

    switch (err) {
        case EOK:
            break;

        case EROFS:
            // Write to a write-protected disk. The write protection may have
            // been turned on after the disk was sensed
            break;

        case ETIMEDOUT:
            // The motor failed to reach its target speed in time. This may be
            // caused by a disk that is hard to turn or some other
            // electro-mechanical problem. AFDDevice_WaitForDiskReady() has
            // already turned the motor off. Keep the drive online so that the
            // next I/O request tries to spin the motor up again. Only a failed
            // seek to track #0 while resetting the drive or sensing a new disk
            // takes the drive offline.
            AFDDevice_MotorOff(self);
            err = EIO;
            break;

        case EDISKCHANGE:
            AFDDevice_MotorOff(self);
            AFDDevice_ResetDriveDiskChange(self);
            const uint8_t status = AFDBus_GetStatus(IODriver_GetProvider(self), self->driveState);
            const bool hasDisk = ((status & kDriveStatus_DiskChanged) == 0) ? true : false;

            if (!hasDisk) {
                err = ENOMEDIUM;
            }
            break;

        default:
            err = EIO;
            break;
    }

    return err;
}


////////////////////////////////////////////////////////////////////////////////
// Track Buffer
////////////////////////////////////////////////////////////////////////////////

#define AFDDevice_GetMFMSector(__self, __offset) \
((ADF_MFMSector*)&(__self)->trackBuffer[__offset])

// Returns the offset of the ADF_MFMSector in slot 'slot' of the write layout
static int16_t AFDDevice_GetSlotOffset(AFDDeviceRef _Nonnull self, int slot)
{
    return (self->params->gapSize + slot * sizeof(ADF_MFMPhysicalSector) + ADF_MFM_SYNC_SIZE) / sizeof(uint16_t);
}

// Returns true if the data of the given sector matches its checksum.
static bool AFDDevice_IsSectorDataGood(const ADF_MFMSector* _Nonnull mfmSector)
{
    ADF_Checksum diskChecksum;

    mfm_decode_bits(&mfmSector->data_checksum.odd_bits, &diskChecksum, 1);
    return diskChecksum == mfm_checksum(mfmSector->data.odd_bits, 2 * ADF_SECTOR_DATA_SIZE / sizeof(uint32_t));
}

// Checks the header of the sector at 'offset' and records the location of the
// sector if the header is good.
static void AFDDevice_RegisterSector(AFDDeviceRef _Nonnull self, int16_t offset, uint8_t targetTrack)
{
    const ADF_MFMSector* mfmSector = AFDDevice_GetMFMSector(self, offset);
    ADF_SectorInfo info;
    ADF_Checksum diskChecksum, myChecksum;

    // Decode the stored sector header checksum, calculate our checksum and make
    // sure that they match. This is not a valid sector if they don't match.
    // The header checksum is calculated based on:
    // - 2 MFM info longwords
    // - 8 MFM sector label longwords
    mfm_decode_bits(&mfmSector->header_checksum.odd_bits, &diskChecksum, 1);
    myChecksum = mfm_checksum(&mfmSector->info.odd_bits, 2 + 8);

    if (diskChecksum != myChecksum) {
        return;
    }


    // MFM decode the sector info long word
    mfm_decode_bits(&mfmSector->info.odd_bits, (uint32_t*)&info, 1);


    // Validate the sector info
    if (info.format != ADF_FORMAT_V1
        || info.track != targetTrack
        || info.sector >= self->sectorsPerTrack
        || info.sectors_until_gap > self->sectorsPerTrack) {
        return;
    }


    // The read DMA covers a bit more than one revolution of the disk. So we may
    // see the first sector(s) after the sync point a second time if the drive
    // spins a little bit fast. We keep the first copy of a sector unless its
    // data is bad.
    const int16_t firstOffset = self->tbSectorOffset[info.sector];
    if (firstOffset != kSectorOffset_Missing && AFDDevice_IsSectorDataGood(AFDDevice_GetMFMSector(self, firstOffset))) {
        return;
    }

    self->tbSectorOffset[info.sector] = offset;
}

// Finds all sectors in the track buffer after a track has been read from disk.
// The data of the sectors is not checked.
static void AFDDevice_ScanTrack(AFDDeviceRef _Nonnull self, uint8_t targetTrack)
{
    const uint16_t* pt = self->trackBuffer;
    const uint16_t* pt_start = pt;
    const uint16_t* pt_limit = &self->trackBuffer[self->dmaReadWordCount];

    for (int i = 0; i < self->sectorsPerTrack; i++) {
        self->tbSectorOffset[i] = kSectorOffset_Missing;
    }


    while (pt < pt_limit) {
        // Find the next MFM sync mark
        // We don't verify the pre-sync words. They may be 0x2AAA or 0xAAAA. Or
        // they are missing altogether because this is the first sector in the
        // track (also saw missing pre-sync words for first sector after the
        // track gap in WinUAE).
        // We don't mandate 2 0x4489 in a row because we sometimes get just one
        // 0x4489. I.e. the first sector read in and the first sector following
        // the track gap. However, with the track gap you sometimes get 2 0x4489
        // and sometimes just one 0x4489... (this may be WinUAE specific too)
        while (pt < pt_limit) {
            if (*pt++ == ADF_MFM_SYNC) {
                if (*pt == ADF_MFM_SYNC) {
                    pt++;
                }
                break;
            }
        }


        // We're done if this isn't a complete sector anymore
        if ((pt + ADF_MFM_SECTOR_SIZE/2) > pt_limit) {
            break;
        }


        // Pick up the sector
        AFDDevice_RegisterSector(self, pt - pt_start, targetTrack);
        pt += ADF_MFM_SECTOR_SIZE/2;
    }

    self->tbTrackNo = targetTrack;
    self->tbIsWriteLayout = false;
}

// Decodes the data of the sector 'sector'. Returns EIO if the sector is missing or
// its data is bad.
static errno_t AFDDevice_DecodeSector(AFDDeviceRef _Nonnull self, int sector, uint8_t* _Nonnull data)
{
    const int16_t offset = self->tbSectorOffset[sector];
    ADF_Checksum diskChecksum, myChecksum;

    if (offset == kSectorOffset_Missing) {
        return EIO;
    }

    const ADF_MFMSector* mfmSector = AFDDevice_GetMFMSector(self, offset);
    mfm_decode_bits(&mfmSector->data_checksum.odd_bits, &diskChecksum, 1);
    myChecksum = mfm_decode_bits_checksum(mfmSector->data.odd_bits, (uint32_t*)data, ADF_SECTOR_DATA_SIZE / sizeof(uint32_t));

    return (diskChecksum == myChecksum) ? EOK : EIO;
}

// Encodes 'data' and replaces the data of the sector 'sector' with it.
static void AFDDevice_EncodeSector(AFDDeviceRef _Nonnull self, int sector, const uint8_t* _Nonnull data)
{
    ADF_MFMSector* mfmSector = AFDDevice_GetMFMSector(self, self->tbSectorOffset[sector]);
    const size_t nLongs = ADF_SECTOR_DATA_SIZE / sizeof(uint32_t);

    mfm_encode_bits((const uint32_t*)data, mfmSector->data.odd_bits, nLongs);

    const ADF_Checksum checksum = mfm_checksum(mfmSector->data.odd_bits, 2 * nLongs);
    mfm_encode_bits(&checksum, &mfmSector->data_checksum.odd_bits, 1);
}

// Writes the info and the header checksum of the sector 'sector', which is stored
// in the slot 'slot' of the write layout. Expects that the sector label is valid.
static void AFDDevice_EncodeSectorHeader(AFDDeviceRef _Nonnull self, int sector, int slot, uint8_t targetTrack)
{
    ADF_MFMSector* mfmSector = AFDDevice_GetMFMSector(self, AFDDevice_GetSlotOffset(self, slot));
    ADF_SectorInfo info;

    info.format = ADF_FORMAT_V1;
    info.track = targetTrack;
    info.sector = sector;
    info.sectors_until_gap = self->sectorsPerTrack - slot;
    mfm_encode_bits((const uint32_t*)&info, &mfmSector->info.odd_bits, 1);

    const ADF_Checksum checksum = mfm_checksum(&mfmSector->info.odd_bits, 2 + 8);
    mfm_encode_bits(&checksum, &mfmSector->header_checksum.odd_bits, 1);
}

// Sets the track buffer up for a write that replaces all sectors of the track
// 'targetTrack'. The data of the sectors is undefined until it is encoded with
// AFDDevice_EncodeSector().
static void AFDDevice_InitTrack(AFDDeviceRef _Nonnull self, uint8_t targetTrack)
{
    for (int i = 0; i < self->sectorsPerTrack; i++) {
        const int16_t offset = AFDDevice_GetSlotOffset(self, i);
        ADF_MFMSector* mfmSector = AFDDevice_GetMFMSector(self, offset);

        memset(&mfmSector->label, 0, sizeof(ADF_MFMSectorLabel));
        AFDDevice_EncodeSectorHeader(self, i, i, targetTrack);
        self->tbSectorOffset[i] = offset;
    }

    self->tbTrackNo = targetTrack;
    self->tbIsWriteLayout = true;
}

// Returns EOK if the buffered track is complete and the data of all sectors is
// good. Returns EIO otherwise.
static errno_t AFDDevice_CheckTrack(AFDDeviceRef _Nonnull self)
{
    if (!self->tbIsWriteLayout) {
        for (int i = 0; i < self->sectorsPerTrack; i++) {
            const int16_t offset = self->tbSectorOffset[i];

            if (offset == kSectorOffset_Missing || !AFDDevice_IsSectorDataGood(AFDDevice_GetMFMSector(self, offset))) {
                return EIO;
            }
        }
    }

    return EOK;
}

// Changes the track buffer from the read to the write layout. Expects that the
// track has been checked with AFDDevice_CheckTrack().
// The sectors keep the order in which they were read. A sector never has to move
// towards the start of the buffer because all the sectors that follow it fit
// between it and the end of the buffer. Thus moving the last sector first ensures
// that we never overwrite a sector that hasn't been moved yet.
// Returns EIO if the sectors are packed so tightly that this isn't true. The
// track buffer is no longer valid in this case.
static errno_t AFDDevice_MakeWriteLayout(AFDDeviceRef _Nonnull self)
{
    int16_t lastOffset = INT16_MAX;

    if (self->tbIsWriteLayout) {
        return EOK;
    }

    for (int slot = self->sectorsPerTrack - 1; slot >= 0; slot--) {
        const int16_t slotOffset = AFDDevice_GetSlotOffset(self, slot);
        int sector = -1;
        int16_t offset = -1;

        // Find the last sector that hasn't been moved yet. The sectors that have
        // been moved are all at or after 'lastOffset'
        for (int i = 0; i < self->sectorsPerTrack; i++) {
            const int16_t o = self->tbSectorOffset[i];

            if (o > offset && o < lastOffset) {
                sector = i;
                offset = o;
            }
        }

        if (sector < 0 || offset > slotOffset) {
            return EIO;
        }

        memmove(&self->trackBuffer[slotOffset], &self->trackBuffer[offset], ADF_MFM_SECTOR_SIZE);
        AFDDevice_EncodeSectorHeader(self, sector, slot, self->tbTrackNo);
        self->tbSectorOffset[sector] = slotOffset;
        lastOffset = offset;
    }

    self->tbIsWriteLayout = true;
    return EOK;
}

// Fills in everything around the sectors and generates the MFM clock bits. The
// track buffer must have the write layout.
static void AFDDevice_FinishTrack(AFDDeviceRef _Nonnull self)
{
    ADF_MFMPhysicalSector* pt = (ADF_MFMPhysicalSector*)&self->trackBuffer[self->params->gapSize/2];

    assert(self->tbTrackNo != -1 && self->tbIsWriteLayout);

    // Track gap
    memset(self->trackBuffer, 0xAA, self->params->gapSize);


    // Sync marks
    for (int i = 0; i < self->sectorsPerTrack; i++) {
        pt[i].sync[0] = ADF_MFM_PRESYNC;
        pt[i].sync[1] = ADF_MFM_PRESYNC;
        pt[i].sync[2] = ADF_MFM_SYNC;
        pt[i].sync[3] = ADF_MFM_SYNC;
    }


    // Extra words to work around the DMA write bug (dropping 3 last bits).
    // These fill the rest of the write DMA (dmaWriteWordCount) so that no
    // uninitialized words are written to the disk
    pt[self->sectorsPerTrack].sync[0] = ADF_MFM_PRESYNC;
    pt[self->sectorsPerTrack].sync[1] = ADF_MFM_PRESYNC;
    pt[self->sectorsPerTrack].sync[2] = ADF_MFM_PRESYNC;
    pt[self->sectorsPerTrack].sync[3] = ADF_MFM_PRESYNC;


    // Adjust the MFM clock bits in the header and data portions of every sector
    // to make them compliant with the MFM spec. Note that we do this for the
    // 1080 bytes of the sector + the 2 words following the sector. The reason is
    // that bit #0 of the last word in the sector data region may be 1 or 0 and
    // depending on that, the MSB in the word following the sector has to be
    // adjusted. So this word may come out as 0xAAAA or 0x2AAA.
    for (int i = 0; i < self->sectorsPerTrack; i++) {
        mfm_adj_clock_bits((uint32_t*)&pt[i].payload, (ADF_MFM_SECTOR_SIZE + ADF_MFM_SYNC_SIZE/2) / sizeof(uint32_t));
    }
}


////////////////////////////////////////////////////////////////////////////////
// Reading & Writing
////////////////////////////////////////////////////////////////////////////////

// Reads the track 'chs' into the track buffer if it isn't already there. Then
// decodes the sector 'chs' to 'data' if 'data' is not NULL. Otherwise checks that
// all sectors of the track are good. Reads the track again if a sector is missing
// or bad.
static errno_t AFDDevice_ReadTrack(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nullable data)
{
    errno_t err = EIO;
    const uint8_t targetTrack = AFDDevice_TrackFromCylinderAndHead(chs);

    for (int8_t retry = 0; retry < self->params->retryCount; retry++) {
        if (self->tbTrackNo != targetTrack) {
            self->tbTrackNo = -1;

            err = AFDDevice_PrepareIO(self, chs);
            if (err != EOK) {
                break;
            }

            err = AFDDevice_DoSyncIO(self, false);
            if (err == EOK) {
                AFDDevice_ScanTrack(self, targetTrack);
            }
        }
        else {
            err = EOK;
        }

        if (err == EOK) {
            err = (data) ? AFDDevice_DecodeSector(self, chs->s, data) : AFDDevice_CheckTrack(self);
        }

        if (err != EIO) {
            // Eg OK, disk changed, drive hardware lost
            break;
        }

        self->tbTrackNo = -1;
        self->readErrorCount++;
    }

    return err;
}

// Writes the track buffer to the track 'chs'.
static errno_t AFDDevice_WriteTrack(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs)
{
    AFDDevice_FinishTrack(self);

    errno_t err = AFDDevice_PrepareIO(self, chs);
    if (err == EOK) {
        err = AFDDevice_DoSyncIO(self, true);
    }

    return err;
}

errno_t AFDDevice_getSector(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs, uint8_t* _Nonnull data, size_t secSize)
{
    return AFDDevice_FinalizeIO(self, AFDDevice_ReadTrack(self, chs, data));
}

// The drive can only write whole tracks. So we collect the sectors in the track
// buffer and write the track once all sectors are there. The track has to be read
// first unless all of its sectors are going to be replaced.
errno_t AFDDevice_beginTrackWrite(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs, scnt_t count)
{
    decl_try_err();

    if (chs->s == 0 && count == self->sectorsPerTrack) {
        if (self->flags.isOnline) {
            AFDDevice_InitTrack(self, AFDDevice_TrackFromCylinderAndHead(chs));
        }
        else {
            // The track buffer may not exist
            err = ENODEV;
        }
    }
    else {
        err = AFDDevice_ReadTrack(self, chs, NULL);
        if (err == EOK) {
            err = AFDDevice_MakeWriteLayout(self);
        }
    }

    return AFDDevice_FinalizeIO(self, err);
}

errno_t AFDDevice_putSector(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs, const uint8_t* _Nonnull data, size_t secSize)
{
    AFDDevice_EncodeSector(self, chs->s, data);

    return EOK;
}

errno_t AFDDevice_endTrackWrite(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs)
{
    // Drops the track buffer if the write fails
    return AFDDevice_FinalizeIO(self, AFDDevice_WriteTrack(self, chs));
}


////////////////////////////////////////////////////////////////////////////////
// Formatting
////////////////////////////////////////////////////////////////////////////////

errno_t AFDDevice_doFormatTrack(AFDDeviceRef _Nonnull self, const chs_t* chs, char fillByte, size_t secSize)
{
    // The odd and even bits of a sector that is filled with a single byte value
    const uint8_t oddBits = (((uint8_t)fillByte) >> 1) & 0x55;
    const uint8_t evenBits = ((uint8_t)fillByte) & 0x55;

    if (!self->flags.isOnline) {
        // The track buffer may not exist
        return AFDDevice_FinalizeIO(self, ENODEV);
    }

    AFDDevice_InitTrack(self, AFDDevice_TrackFromCylinderAndHead(chs));

    for (int i = 0; i < self->sectorsPerTrack; i++) {
        ADF_MFMSector* mfmSector = AFDDevice_GetMFMSector(self, self->tbSectorOffset[i]);

        // The data checksum is 0 because every long word appears an even number
        // of times
        memset(mfmSector->data.odd_bits, oddBits, ADF_SECTOR_DATA_SIZE);
        memset(mfmSector->data.even_bits, evenBits, ADF_SECTOR_DATA_SIZE);
        memset(&mfmSector->data_checksum, 0, sizeof(ADF_MFMChecksum));
    }

    return AFDDevice_FinalizeIO(self, AFDDevice_WriteTrack(self, chs));
}


class_func_defs(AFDDevice, IOSynchronousDiskDevice,
override_func_def(deinit, AFDDevice, Object)
override_func_def(willStop, AFDDevice, IOSynchronousDiskDevice)
override_func_def(doTimedWork, AFDDevice, IOSynchronousDiskDevice)
override_func_def(getBootPriority, AFDDevice, IODiskDevice)
override_func_def(getDriverDFSInfo, AFDDevice, IODiskDevice)
override_func_def(getSector, AFDDevice, IOSynchronousDiskDevice)
override_func_def(beginTrackWrite, AFDDevice, IOSynchronousDiskDevice)
override_func_def(endTrackWrite, AFDDevice, IOSynchronousDiskDevice)
override_func_def(putSector, AFDDevice, IOSynchronousDiskDevice)
override_func_def(doFormatTrack, AFDDevice, IOSynchronousDiskDevice)
override_func_def(doSenseDisk, AFDDevice, IOSynchronousDiskDevice)
);
