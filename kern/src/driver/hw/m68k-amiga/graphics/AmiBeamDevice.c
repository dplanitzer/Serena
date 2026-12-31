// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "AmiBeamDevice.h"
#include "gdc.h"
#include <hal/hw/m68k-amiga/chipset.h>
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

errno_t AmiBeamDevice_onFirstOpen(IODriverRef _Nonnull _Locked self, fd_flags_t flags)
{
    gdcLock();
    gdcSetLightPenEnabled(true);
    gdcUnlock();

    return EOK;
}

void AmiBeamDevice_onLastClose(IODriverRef _Nonnull _Locked self)
{
    gdcLock();
    gdcSetLightPenEnabled(false);
    gdcUnlock();
}

// Reads VPOSR:VHPOSR as one long word
static uint32_t _read_vposr_long(void)
{
    return *((volatile uint32_t*)&hw_chips->vposr);
}

// The light pen latches the beam counters when it sees the beam. They stay frozen
// until line 20 of the next frame. If the pen doesn't see the beam then the counters
// are frozen at the end of the frame.
// See Amiga Hardware Reference Manual, "Reading the Light Pen Registers".
bool AmiBeamDevice_getBeamPosition(AmiBeamDeviceRef _Nonnull self, int16_t* _Nonnull x, int16_t* _Nonnull y)
{
    const uint32_t posr0 = _read_vposr_long();
    const uint32_t posr1 = _read_vposr_long();

    // The counters are running if the two values are different: we got called too
    // late. The horizontal counter advances every 280ns. So there is always a
    // difference in this case.
    // The light pen hasn't triggered if (V8..V0, H8..H1) is not below V=261
    if (posr0 != posr1 || (posr0 & 0x0001ffff) >= 0x10500) {
        return false;
    }

    *x = (posr0 & 0x000000ff) << 1;
    *y = (posr0 & 0x0001ff00) >> 8;

    // Bit 31 is the LOF (long frame) bit of VPOSR
    gdcConvertBeamToScreen(x, y, (posr0 & 0x80000000) != 0);

    return true;
}


class_func_defs(AmiBeamDevice, IOHIDBeamDevice,
override_func_def(onFirstOpen, AmiBeamDevice, IODriver)
override_func_def(onLastClose, AmiBeamDevice, IODriver)
override_func_def(getBeamPosition, AmiBeamDevice, IOHIDBeamDevice)
);
