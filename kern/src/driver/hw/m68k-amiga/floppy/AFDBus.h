// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#ifndef AFDBus_h
#define AFDBus_h

#include <driver/IODriver.h>


typedef uint8_t   DriveState;       // Per-drive hardware state


// Drive types (drive IDs). These are #defines and not enum constants because
// they don't fit into an int (C99 6.7.2.2p2)
#define kDriveType_None     0x00000000u     // No drive connected
#define kDriveType_3_5_DD   0xffffffffu     // 3.5" DD drive, or 3.5" HD drive with a DD disk or no disk in it
#define kDriveType_3_5_HD   0x55555555u     // 3.5" HD drive with a HD disk in it
#define kDriveType_5_25     0xaaaaaaaau     // 5.25" drive
// Note: the documented IDs are 0x55555555 for a 5.25" drive and 0xaaaaaaaa for a
// 3.5" HD drive with a HD disk. The ID read sequence that we (and Linux) use
// returns an ID starting one bit later. Thus the values for these two drive types
// are swapped here.
//
// Note: a HD drive returns the HD ID only while a HD disk is inserted. So the type
// of a 3.5" drive may change every time the disk is changed.


enum DriveStatus {
    kDriveStatus_DiskChanged = 0x04,
    kDriveStatus_IsReadOnly = 0x08,
    kDriveStatus_AtTrack0 = 0x10,
    kDriveStatus_DiskReady = 0x20
};


enum Precompensation {
    kPrecompensation_0ns = 0,
    kPrecompensation_140ns = 1,
    kPrecompensation_280ns = 2,
    kPrecompensation_560ns = 3
};

typedef struct DriveParams {
    uint32_t    driveType;
    int8_t      heads;
    int8_t      cylinders;
    int8_t      sectorsPerTrack;
    int16_t     gapSize;        // track gap size in bytes
    int8_t      precomp_00;     // 0ns
    int8_t      precomp_01;     // 140ns
    int8_t      precomp_10;     // 280ns
    int8_t      precomp_11;     // 560ns
    int8_t      retryCount;
} DriveParams;


// The floppy controller. The Amiga has just one single floppy DMA channel
// which is shared by all drives.
final_class(AFDBus, IODriver);


extern errno_t AFDBus_Create(AFDBusRef _Nullable * _Nonnull pOutSelf);


//
// Internal APIs
//

extern const DriveParams   kDriveParams_3_5_DD;
extern const DriveParams   kDriveParams_3_5_HD;
extern const DriveParams   kDriveParams_5_25;

extern DriveState AFDBus_ResetDrive(AFDBusRef _Nonnull self, int drive);

extern uint32_t AFDBus_GetDriveType(AFDBusRef _Nonnull self, DriveState* _Nonnull cb);

// Detects the type of the drive 'drive' and returns the matching drive parameters.
// Returns NULL if no drive is connected or the drive type is not supported. Note
// that the drive motor is off when this function returns.
extern const DriveParams* _Nullable AFDBus_GetDriveParams(AFDBusRef _Nonnull self, int drive, DriveState* _Nonnull cb);

extern uint8_t AFDBus_GetStatus(AFDBusRef _Nonnull self, DriveState cb);

extern void AFDBus_SetMotor(AFDBusRef _Nonnull self, DriveState* _Nonnull cb, bool onoff);
extern void AFDBus_SelectHead(AFDBusRef _Nonnull self, DriveState* _Nonnull cb, int head);
extern void AFDBus_StepHead(AFDBusRef _Nonnull self, DriveState cb, int delta);

extern errno_t AFDBus_Dma(AFDBusRef _Nonnull self, DriveState cb, uint16_t precompensation, uint16_t* _Nonnull pData, int16_t nWords, bool bWrite);

#endif /* AFDBus_h */
