//
//  AFDBus.h
//  kernel
//
//  Created by Dietmar Planitzer on 2/12/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#ifndef AFDBus_h
#define AFDBus_h

#include <driver/IODriver.h>


typedef uint8_t   DriveState;       // Per-drive hardware state


// Drive types (drive IDs). These are #defines and not enum constants because
// they don't fit into an int (C99 6.7.2.2p2)
#define kDriveType_None 0x00000000u     // No drive connected
#define kDriveType_3_5  0xffffffffu     // 3.5" drive
#define kDriveType_5_25 0xaaaaaaaau     // 5.25" drive
// Note: the Hardware Reference Manual lists 0x55555555 for a 5.25" drive. The
// ID read sequence that we (and AmigaOS and Linux) use returns this ID
// starting one bit later as 0xaaaaaaaa.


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

extern const DriveParams   kDriveParams_3_5;
extern const DriveParams   kDriveParams_5_25;

extern DriveState AFDBus_ResetDrive(AFDBusRef _Nonnull self, int drive);

extern uint32_t AFDBus_GetDriveType(AFDBusRef _Nonnull self, DriveState* _Nonnull cb);
extern uint8_t AFDBus_GetStatus(AFDBusRef _Nonnull self, DriveState cb);

extern void AFDBus_SetMotor(AFDBusRef _Nonnull self, DriveState* _Nonnull cb, bool onoff);
extern void AFDBus_SelectHead(AFDBusRef _Nonnull self, DriveState* _Nonnull cb, int head);
extern void AFDBus_StepHead(AFDBusRef _Nonnull self, DriveState cb, int delta);

extern errno_t AFDBus_Dma(AFDBusRef _Nonnull self, DriveState cb, uint16_t precompensation, uint16_t* _Nonnull pData, int16_t nWords, bool bWrite);

#endif /* AFDBus_h */
