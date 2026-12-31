// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AFDDevicePriv_h
#define AFDDevicePriv_h

#include "AFDBus.h"
#include "AFDDevice.h"
#include <machine/amiga/adf.h>


// Floppy motor state
enum {
    kMotor_Off = 0,             // Motor not spinning at all
    kMotor_SpinningUp = 1,      // Motor turned on recently and spinning up to target speed
    kMotor_AtTargetSpeed = 2    // Motor is at target speed, disk read/write is permissible 
};

// Marks a sector that doesn't exist in the track buffer
#define kSectorOffset_Missing   (-1)


// DMA track size (R/W):
// DD: 1660 + 11 * 1088 -> 13,628 bytes
// HD: 3320 + 22 * 1088 -> 27,256 bytes
// AmigaDOS used a 14,716 bytes buffer (1660 + 12 * 1088 since it didn't use
// hardware sync).
#define DMA_BYTE_SIZE(__params) ((__params)->gapSize + (__params)->sectorsPerTrack * (ADF_MFM_SYNC_SIZE + ADF_MFM_SECTOR_SIZE))


// Stores the state of a single floppy drive.
final_class_ivars(AFDDevice, IOSynchronousDiskDevice,

    // Track buffer. Holds the MFM encoded track #tbTrackNo. The disk DMA reads
    // from and writes to this buffer. Sectors are decoded and encoded one by one
    // when they are requested. The layout of the buffer is one of:
    // - read layout: whatever the DMA has picked up. The first sector is the one
    //   that came by first and the gap is somewhere between two sectors. The
    //   sector headers are good but the sector data has not been checked yet
    // - write layout: the gap followed by all sectors back to back, in any order.
    //   All sectors are good
    uint16_t* _Nonnull      trackBuffer;
    int16_t                 dmaReadWordCount;
    int16_t                 dmaWriteWordCount;
    int16_t                 tbSectorOffset[ADF_MAX_SECS_PER_TRACK];     // Sector number -> offset of its ADF_MFMSector in the track buffer in terms of words; kSectorOffset_Missing if the sector wasn't found
    int16_t                 tbTrackNo;                                  // -1 -> no track buffered
    bool                    tbIsWriteLayout;

    // Disk geometry. Changes if a DD disk is replaced with a HD disk and vice versa
    const DriveParams* _Nonnull params;
    int8_t                      sectorsPerTrack;

    int8_t                  bufferedSectorsPerTrack;            // Track buffer is big enough for a track with this many sectors; 0 -> no buffer allocated yet

    int                     readErrorCount;                     // Number of read errors since last disk driver reset / disk change

    int8_t                  head;                               // currently selected drive head; -1 means unknown -> need to call AFDDevice_ResetDrive()
    int8_t                  cylinder;                           // currently selected drive cylinder; -1 means unknown -> need to call AFDDevice_ResetDrive()
    int8_t                  drive;                              // drive number that this fd object represents
    DriveState              driveState;                         // current drive hardware state as maintained by the floppy controller

    nanotime_t              motorOffTime;                       // when to turn the motor off; NANOTIME_INF if the motor is off
    nanotime_t              diskCheckTime;                      // when to check for a disk change; NANOTIME_INF if the drive is offline

    struct __fdFlags {
        unsigned int    wasMostRecentSeekInward:1;
        unsigned int    motorState:2;
        unsigned int    shouldResetDiskChangeStepInward:1;  // tells the reset-disk-change function in which direction to step to trigger a reset of the disk change hardware bit
        unsigned int    isOnline:1;                         // true if a drive is connected
        unsigned int    dkCount:4;
        unsigned int    dkCountMax:4;
        unsigned int    reserved:19;
    }                       flags;
);


extern errno_t AFDDevice_Create(int drive, DriveState ds, const DriveParams* _Nonnull params, AFDDeviceRef _Nullable * _Nonnull pOutDisk);
static void AFDDevice_EstablishInitialDriveState(AFDDeviceRef _Nonnull self);
static void AFDDevice_Reset(AFDDeviceRef _Nonnull self);
static errno_t AFDDevice_SetParams(AFDDeviceRef _Nonnull self, const DriveParams* _Nonnull params);
static void AFDDevice_OnMediaChanged(AFDDeviceRef _Nonnull self);
static void AFDDevice_OnHardwareLost(AFDDeviceRef _Nonnull self);

static void AFDDevice_MotorOn(AFDDeviceRef _Nonnull self);
static void AFDDevice_MotorOff(AFDDeviceRef _Nonnull self);
static errno_t AFDDevice_WaitForDiskReady(AFDDeviceRef _Nonnull self);

static errno_t AFDDevice_SeekToTrack_0(AFDDeviceRef _Nonnull self);
static void AFDDevice_SeekTo(AFDDeviceRef _Nonnull self, int cylinder, int head);

static void AFDDevice_ResetDriveDiskChange(AFDDeviceRef _Nonnull self);
static void AFDDevice_CheckDiskChange(AFDDeviceRef _Nonnull self);
static void AFDDevice_SetDiskChangeCounter(AFDDeviceRef _Nonnull self, bool hasDisk);

static errno_t AFDDevice_PrepareIO(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs);
static errno_t AFDDevice_DoSyncIO(AFDDeviceRef _Nonnull self, bool bWrite);
static errno_t AFDDevice_FinalizeIO(AFDDeviceRef _Nonnull self, errno_t err);

#define AFDDevice_TrackFromCylinderAndHead(__chs) (2*(__chs->c) + (__chs->h))

#endif /* AFDDevicePriv_h */
