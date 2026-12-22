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

enum {
    kSectorState_Ok =  0,
    kSectorState_Missing,
    kSectorState_BadDataChecksum,
    kSectorState_NotUnique,
};


// DMA track size (R/W):
// DD: 1660 + 11 * 1088 -> 13,628 bytes
// HD: 3320 + 22 * 1088 -> 27,256 bytes
// AmigaDOS used a 14,716 bytes buffer (1660 + 12 * 1088 since it didn't use
// hardware sync).
#define DMA_BYTE_SIZE(__params) ((__params)->gapSize + (__params)->sectorsPerTrack * (ADF_MFM_SYNC_SIZE + ADF_MFM_SECTOR_SIZE))

// Size of the track buffer in bytes
#define TRACK_BUFFER_BYTE_SIZE(__sectorsPerTrack) (sizeof(ADF_Sector) * (__sectorsPerTrack))


// Stores the state of a single floppy drive.
final_class_ivars(AFDDevice, DiskDriver,

    // DMA buffer
    uint16_t* _Nonnull      dmaBuffer;
    int16_t                 dmaReadWordCount;
    int16_t                 dmaWriteWordCount;

    // Track buffer
    ADF_Sector* _Nonnull    trackBuffer;
    int8_t                  tbSectorState[ADF_MAX_SECS_PER_TRACK];
    int16_t                 tbTrackNo;

    // Disk geometry. Changes if a DD disk is replaced with a HD disk and vice versa
    const DriveParams* _Nonnull params;
    int8_t                      sectorsPerTrack;

    int8_t                  bufferedSectorsPerTrack;            // DMA and track buffer are big enough for a track with this many sectors; 0 -> no buffers allocated yet

    int                     readErrorCount;                     // Number of read errors since last disk driver reset / disk change

    int8_t                  head;                               // currently selected drive head; -1 means unknown -> need to call AFDDevice_ResetDrive()
    int8_t                  cylinder;                           // currently selected drive cylinder; -1 means unknown -> need to call AFDDevice_ResetDrive()
    int8_t                  drive;                              // drive number that this fd object represents
    DriveState              driveState;                         // current drive hardware state as maintained by the floppy controller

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
static void AFDDevice_DelayedMotorOff(AFDDeviceRef _Nonnull self);
static void AFDDevice_CancelDelayedMotorOff(AFDDeviceRef _Nonnull self);

static errno_t AFDDevice_SeekToTrack_0(AFDDeviceRef _Nonnull self);
static void AFDDevice_SeekTo(AFDDeviceRef _Nonnull self, int cylinder, int head);

static void AFDDevice_ResetDriveDiskChange(AFDDeviceRef _Nonnull self);
static void AFDDevice_CheckDiskChange(AFDDeviceRef _Nonnull self);
static void AFDDevice_SetDiskChangeCounter(AFDDeviceRef _Nonnull self);

static errno_t AFDDevice_PrepareIO(AFDDeviceRef _Nonnull self, const chs_t* _Nonnull chs);
static errno_t AFDDevice_DoSyncIO(AFDDeviceRef _Nonnull self, bool bWrite);
static errno_t AFDDevice_FinalizeIO(AFDDeviceRef _Nonnull self, errno_t err);

#define AFDDevice_TrackFromCylinderAndHead(__chs) (2*(__chs->c) + (__chs->h))

#endif /* AFDDevicePriv_h */
