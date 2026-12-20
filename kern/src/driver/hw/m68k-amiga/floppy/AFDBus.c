//
//  AFDBus.c
//  kernel
//
//  Created by Dietmar Planitzer on 2/12/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include "AFDBus.h"
#include "AFDDevicePriv.h"
#include <driver/IOLib.h>
#include <ext/nanotime.h>
#include <hal/clock.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <hal/hw/m68k-amiga/cia8520.h>
#include <hal/irq.h>
#include <machine/amiga/adf.h>
#include <sched/cnd.h>
#include <sched/mtx.h>
#include <sched/sem.h>
#include <sched/vcpu.h>


const DriveParams   kDriveParams_3_5 = {
    kDriveType_3_5,
    ADF_HEADS_PER_CYL,
    ADF_CYLS_PER_DISK,
    ADF_CYLS_PER_DISK/2,    // 0ns
    INT8_MAX,               // 140ns
    INT8_MAX,               // 280ns
    INT8_MAX,               // 560ns
    8,
};

const DriveParams   kDriveParams_5_25 = {
    kDriveType_3_5,
    2,
    40,
    20,                     // 0ns
    INT8_MAX,               // 140ns
    INT8_MAX,               // 280ns
    INT8_MAX,               // 560ns
    8,
};

IOCATS_DEF(g_cats, IOBUS_PROPRIETARY);


#define MAX_FLOPPY_DISK_DRIVES  4

final_class_ivars(AFDBus, IODriver,
    mtx_t               mtx;        // Used to ensure that we issue commands to the hardware atomically since all drives share the same CIA and DMA register set
    cnd_t               cv;
    sem_t               done_sem;   // Semaphore indicating whether the DMA is done
    struct __fdcFlags {
        unsigned int        inUse:1;
        unsigned int        reserved:31;
    }                   flags;
);


static void AFDBus_Destroy(AFDBusRef _Nullable self);
static void _AFDBus_SetMotor(AFDBusRef _Locked _Nonnull self, DriveState* _Nonnull cb, bool onoff);
static void _AFDBus_LockIdle(AFDBusRef _Nonnull self);
static void _disk_block_irq(AFDBusRef _Nonnull self);


// Locks the bus and waits until no DMA is in progress. Every function that
// changes the CIA B port B (drive select, motor, side, step) must use this
// instead of a plain mtx_lock() because AFDBus_Dma() drops the lock while the
// DMA is running and the DMA requires that its drive stays selected until it
// is done. Selecting another drive in the middle of a DMA would cut off the
// read or write.
static void _AFDBus_LockIdle(AFDBusRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    while (self->flags.inUse) {
        (void)cnd_wait(&self->cv, &self->mtx);
    }
}

// Creates the floppy controller
errno_t AFDBus_Create(AFDBusRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    AFDBusRef self;
    
    try(IODriver_Create(class(AFDBus), g_cats, (IODriverRef*)&self));

    mtx_init(&self->mtx);
    cnd_init(&self->cv);
    sem_init(&self->done_sem, 0);

    *pOutSelf = self;
    return EOK;

catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

// Destroys the floppy controller.
static void AFDBus_deinit(AFDBusRef _Nonnull self)
{
    sem_deinit(&self->done_sem);
    cnd_deinit(&self->cv);
    mtx_deinit(&self->mtx);
}

static void AFDBus_ScanBus(AFDBusRef _Nonnull self)
{
    for (size_t slotId = 0; slotId < MAX_FLOPPY_DISK_DRIVES; slotId++) {
        DriveState ds = AFDBus_ResetDrive(self, slotId);
        const uint32_t dt = AFDBus_GetDriveType(self, &ds);
        const DriveParams* dp = NULL;
        AFDDeviceRef drive;
        
        switch (dt) {
            case kDriveType_3_5:    dp = &kDriveParams_3_5; break;
            case kDriveType_5_25:   dp = &kDriveParams_5_25; break;
            default:                break;
        }

        if (dp) {
            const errno_t err = AFDDevice_Create(slotId, ds, dp, &drive);
            
            if (err == EOK) {
                IODriver_Launch(drive, (IODriverRef)self);
                Object_Release(drive);
            }
        }
    }
}

errno_t AFDBus_start(AFDBusRef _Nonnull self)
{
    irq_set_direct_handler(IRQ_ID_DISK_BLOCK, (irq_direct_func_t)_disk_block_irq, self);
    irq_enable_src(IRQ_ID_DISK_BLOCK);

    return EOK;
}

void AFDBus_onLaunched(AFDBusRef _Nonnull self)
{
    // Discover as many floppy drives as possible. We ignore drives that generate
    // an error while trying to initialize them.
    AFDBus_ScanBus(self);
}

bool AFDBus_stop(AFDBusRef _Nonnull _Locked self)
{
    irq_disable_src(IRQ_ID_DISK_BLOCK);
    return true;
}

bool AFDBus_isExclusive(AFDBusRef _Nonnull self)
{
    return false;
}

DriveState AFDBus_ResetDrive(AFDBusRef _Nonnull self, int drive)
{
    uint8_t r;

    // motor off; all drives deselected; head 0; stepping off
    r = CIAB_PRBF_DSKMTR | CIAB_PRBF_DSKSELALL | CIAB_PRBF_DSKSTEP;
    
    // select 'drive'
    r &= ~(1 << (CIAB_PRBB_DSKSEL0 + (drive & 0x03)));

    // Make sure that the motor is off and then deselect the drive
    _AFDBus_LockIdle(self);
    hw_cia_b->prb = r;
    IODelay(1);
    hw_cia_b->prb = r | CIAB_PRBF_DSKSELALL;
    mtx_unlock(&self->mtx);

    return r;
}

// Detects and returns the drive type
uint32_t AFDBus_GetDriveType(AFDBusRef _Nonnull self, DriveState* _Nonnull cb)
{
    uint32_t dt = 0;

    _AFDBus_LockIdle(self);

    // Reset the drive's serial register
    _AFDBus_SetMotor(self, cb, true);
    IODelay(1);
    _AFDBus_SetMotor(self, cb, false);

    // Read the bits from MSB to LSB
    const uint8_t r = *cb;
    for (int bit = 31; bit >= 0; bit--) {
        hw_cia_b->prb = r;
        IODelay(1);
        const uint8_t pra = hw_cia_a->pra;
        const uint32_t rdy = (~(pra >> CIAA_PRAB_DSKRDY)) & 1u;
        dt |= (rdy << (uint32_t)bit);
        IODelay(1);
        hw_cia_b->prb = r | CIAB_PRBF_DSKSELALL;
    }

    mtx_unlock(&self->mtx);

    return dt;
}

// Returns the current drive status
uint8_t AFDBus_GetStatus(AFDBusRef _Nonnull self, DriveState cb)
{
    _AFDBus_LockIdle(self);
    hw_cia_b->prb = cb;
    IODelay(1);
    const uint8_t r = hw_cia_a->pra;
    IODelay(1);
    hw_cia_b->prb = cb | CIAB_PRBF_DSKSELALL;
    mtx_unlock(&self->mtx);

    return ~r & (CIAA_PRAF_DSKRDY | CIAA_PRAF_DSKTK0 | CIAA_PRAF_DSKWPRO | CIAA_PRAF_DSKCHNG);
}

// Turns the motor for drive 'drive' on or off. This function does not wait for
// the motor to reach its final speed.
static void _AFDBus_SetMotor(AFDBusRef _Nonnull _Locked self, DriveState* _Nonnull cb, bool onoff)
{
    // Make sure that none of the drives are selected since a drive latches the
    // motor state when it is selected
    hw_cia_b->prb |= CIAB_PRBF_DSKSELALL;
    IODelay(1);


    // Turn the motor on/off
    const uint8_t r = (onoff) ? *cb & ~CIAB_PRBF_DSKMTR : *cb | CIAB_PRBF_DSKMTR;
    hw_cia_b->prb = r;
    *cb = r;


    // Deselect all drives
    IODelay(1);
    hw_cia_b->prb = r | CIAB_PRBF_DSKSELALL;
}

// Turns the motor for drive 'drive' on or off. This function does not wait for
// the motor to reach its final speed.
void AFDBus_SetMotor(AFDBusRef _Nonnull self, DriveState* _Nonnull cb, bool onoff)
{
    _AFDBus_LockIdle(self);
    _AFDBus_SetMotor(self, cb, onoff);
    mtx_unlock(&self->mtx);
}

void AFDBus_SelectHead(AFDBusRef _Nonnull self, DriveState* _Nonnull cb, int head)
{
    _AFDBus_LockIdle(self);

    // Update the disk side bit
    const uint8_t r = (head == 0) ? *cb | CIAB_PRBF_DSKSIDE : *cb & ~CIAB_PRBF_DSKSIDE;
    hw_cia_b->prb = r;
    *cb = r;


    // Deselect all drives
    IODelay(1);
    hw_cia_b->prb = r | CIAB_PRBF_DSKSELALL;

    mtx_unlock(&self->mtx);
}

// Steps the drive head one cylinder towards the inside (+1) or the outside (-1)
// of the drive.
void AFDBus_StepHead(AFDBusRef _Nonnull self, DriveState cb, int delta)
{
    _AFDBus_LockIdle(self);

    // Update the seek direction bit
    uint8_t r = (delta < 0) ? cb | CIAB_PRBF_DSKDIR : cb & ~CIAB_PRBF_DSKDIR;
    hw_cia_b->prb = r;
    

    // Execute the step pulse
    r |= CIAB_PRBF_DSKSTEP;
    hw_cia_b->prb = r;
    IODelay(1);

    r &= ~CIAB_PRBF_DSKSTEP;
    hw_cia_b->prb = r;
    IODelay(1);

    r |= CIAB_PRBF_DSKSTEP;
    hw_cia_b->prb = r;
    IODelay(1);


    // Deselect all drives
    hw_cia_b->prb = cb | CIAB_PRBF_DSKSELALL;

    mtx_unlock(&self->mtx);
}

static void _disk_block_irq(AFDBusRef _Nonnull self)
{
    sem_post(&self->done_sem);
}

// Synchronously reads/writes 'nWords' 16bit words from/to the given word buffer.
// Blocks the caller until the DMA is available and all words have been
// transferred from disk. Returns EOK on success, EDISKCHANGE if a disk change
// has been detected, EROFS if this is a write and the disk is write protected
// and EIO on any other error.
errno_t AFDBus_Dma(AFDBusRef _Nonnull self, DriveState cb, uint16_t precompensation, uint16_t* _Nonnull pData, int16_t nWords, bool bWrite)
{
    decl_try_err();
    uint8_t status;

    mtx_lock(&self->mtx);

    while (self->flags.inUse && err == EOK) {
        err = cnd_wait(&self->cv, &self->mtx);
    }
    if (err != EOK) {
        mtx_unlock(&self->mtx);
        return EIO;
    }

    self->flags.inUse = 1;


    // Select the drive and turn off the DMA
    hw_cia_b->prb = cb;
    hw_chips->dsklen = 0x4000;
    IODelay(1000);  //1ms


    // Check for disk change
    status = ~(hw_cia_a->pra);
    if ((status & CIAA_PRAF_DSKCHNG) == CIAA_PRAF_DSKCHNG) {
        throw(EDISKCHANGE);
    }


    // Check for disk-write-protected if this is a write
    if (bWrite) {
        if ((status & CIAA_PRAF_DSKWPRO) == CIAA_PRAF_DSKWPRO) {
            throw(EROFS);
        }
    }


    // Prepare the DMA
    hw_chips->dskpt = pData;
    hw_chips->adkcon = 0x7f00;
    if (bWrite) {
        hw_chips->adkcon = 0x9100 | ((precompensation & 0x03) << 13);
    }
    else {
        hw_chips->adkcon = 0x9500;
        hw_chips->dsksync = ADF_MFM_SYNC;
    }
    hw_chips->dmacon = 0x8210;

    uint16_t dlen = 0x8000 | (nWords & 0x3fff);
    if (bWrite) {
        dlen |= (1 << 14);
    }


    // Drop a stale DMA-done signal. A DMA that timed out may have completed
    // after we gave up on it. Its signal would otherwise end the wait for this
    // DMA right away. The DMA is off at this point, so no new signal can come
    // in until we turn it on below
    while (sem_trywait(&self->done_sem)) {}


    // Turn DMA on
    hw_chips->dsklen = dlen;
    hw_chips->dsklen = dlen;

    mtx_unlock(&self->mtx);


    // Wait for the DMA to complete
    nanotime_t now, dly, deadline;
    
    clock_gettime(g_mono_clock, &now);
    nanotime_from_ms(&dly, 500);
    nanotime_add(&deadline, &now, &dly);
    err = sem_timedwait(&self->done_sem, &deadline);
    if (err != EOK) {
        // DMA timed out
        err = EIO;
    }


    mtx_lock(&self->mtx);

    // Turn DMA off
    hw_chips->dsklen = 0x4000;   // Floppy DMA off
    hw_chips->dmacon = 0x10;     // Floppy DMA off
    hw_chips->adkcon = 0x400;    // Sync detection off


    // Check for disk change
    status = ~(hw_cia_a->pra);
    if ((status & CIAA_PRAF_DSKCHNG) == CIAA_PRAF_DSKCHNG) {
        err = EDISKCHANGE;
    }


    // Wait for everything to settle if we just completed a write
    if (bWrite) {
        IOSleep(2);  // 2ms
    }

catch:
    // Deselect all drives and make the DMA available to the next request. Note
    // that we must do this on the error paths too, otherwise all following DMA
    // requests would block forever
    hw_cia_b->prb = cb | CIAB_PRBF_DSKSELALL;

    self->flags.inUse = 0;
    cnd_broadcast(&self->cv);
    mtx_unlock(&self->mtx);

    return err;
}


class_func_defs(AFDBus, IODriver,
override_func_def(deinit, AFDBus, Object)
override_func_def(start, AFDBus, IODriver)
override_func_def(onLaunched, AFDBus, IODriver)
override_func_def(stop, AFDBus, IODriver)
override_func_def(isExclusive, AFDBus, IODriver)
);
