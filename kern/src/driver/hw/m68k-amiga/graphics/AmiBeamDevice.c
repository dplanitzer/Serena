//
//  AmiBeamDevice.c
//  kernel
//
//  Created by Dietmar Planitzer on 7/8/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "AmiBeamDevice.h"
#include "gdc.h"
#include <hal/hw/m68k-amiga/chipset.h>
#include <hal/hw/m68k-amiga/cia8520.h>
#include <kpi/hid.h>

IOCATS_DEF(g_cats, IOHID_BEAM);


errno_t AmiBeamDevice_Create(AmiBeamDeviceRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    AmiBeamDeviceRef self;
    
    try(IODriver_Create(class(AmiBeamDevice), g_cats, (IODriverRef*)&self));

    *pOutSelf = self;
    return EOK;

catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

errno_t AmiBeamDevice_doOpen(IODriverRef _Nonnull _Locked self, fd_flags_t flags)
{
    const errno_t err = IODriver_Super_DoOpen(AmiBeamDevice, flags);

    if (err == EOK) {
        gdcLock();
        gdcSetLightPenEnabled(true);
        gdcUnlock();
    }

    return err;
}

void AmiBeamDevice_doClose(IODriverRef _Nonnull _Locked self)
{
    IODriver_Super_DoClose(AmiBeamDevice);

    gdcLock();
    gdcSetLightPenEnabled(false);
    gdcUnlock();
}

// Waits until the CIA B TOD counter (counts horizontal syncs) has advanced.
// Only reads the low byte: reading the high byte would latch the counter until
// the next read of the low byte.
static void _wait_for_next_scanline(void)
{
    const uint8_t ol = hw_cia_b->todlo;

    while (hw_cia_b->todlo == ol) {
    }
}

// Reads VPOSR:VHPOSR as one long word
static uint32_t _read_vposr_long(void)
{
    return *((volatile uint32_t*)&hw_chips->vposr);
}

bool AmiBeamDevice_getBeamPosition(AmiBeamDeviceRef _Nonnull self, int16_t* _Nonnull x, int16_t* _Nonnull y)
{
    bool r = false;

    // Read VPOSR:VHPOSR first time
    const uint32_t posr0 = _read_vposr_long();


    // Wait for "scanline" microseconds
    _wait_for_next_scanline();


    // Read VPOSR:VHPOSR a second time
    const uint32_t posr1 = _read_vposr_long();



    // Check whether the light pen triggered: the latched value doesn't change
    // and (V8..V0, H8..H1) is below V=261.
    // See Amiga Hardware Reference Manual, "Reading the Light Pen Registers".
    if (posr0 == posr1) {
        if ((posr0 & 0x0001ffff) < 0x10500) {
            *x = (posr0 & 0x000000ff) << 1;
            *y = (posr0 & 0x1ff00) >> 8;

            // Bit 31 is the LOF (long frame) bit of VPOSR
            if (gdcIsInterlaced() && ((posr0 & 0x80000000) != 0)) {
                // long frame (odd field) is offset in Y by one
                *y += 1;
            }
            r = true;
        }
    }

    return r;
}


class_func_defs(AmiBeamDevice, IOHIDBeamDevice,
override_func_def(doOpen, AmiBeamDevice, IODriver)
override_func_def(doClose, AmiBeamDevice, IODriver)
override_func_def(getBeamPosition, AmiBeamDevice, IOHIDBeamDevice)
);
