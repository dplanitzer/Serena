//
//  AmiPotgo.c
//  kernel
//
//  Created by Dietmar Planitzer on 12/19/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "AmiPotgo.h"
#include <hal/irq.h>
#include <hal/hw/m68k-amiga/chipset.h>

// OUTxx and DATxx bits of the left (port 0) and right (port 1) game port
#define POTGO_PORT0_BITS    (POTGORF_OUTLY | POTGORF_DATLY | POTGORF_OUTLX | POTGORF_DATLX)
#define POTGO_PORT1_BITS    (POTGORF_OUTRY | POTGORF_DATRY | POTGORF_OUTRX | POTGORF_DATRX)


// Shadow copy of the write-only POTGO register. The reset code initializes
// POTGO to $FF00 (all pins outputs, driven high). The START bit is never stored
// here.
// The shadow variable is the only reliable record of what's currently written
// to POTGO. Without it, one port's driver couldn't change its own pins without
// guessing at, or clobbering, the other port's settings.
// Note that the POTGOR/POTINP register returns the *current logic levels* on
// the four bidirectional controller pins.
static uint16_t g_potgo = POTGO_PORT0_BITS | POTGO_PORT1_BITS;


void AmiPotgo_SetPortMode(int port, int mode)
{
    const uint16_t portBits = (port == 0) ? POTGO_PORT0_BITS : POTGO_PORT1_BITS;

    // Mask IRQs to make the shadow update and the register write atomic with
    // respect to other port drivers
    const unsigned sim = irq_set_mask(IRQ_MASK_ALL);
    if (mode == kAmiPotgo_Analog) {
        g_potgo &= ~portBits;
    }
    else {
        g_potgo |= portBits;
    }
    hw_chips->potgo = g_potgo;
    irq_restore_mask(sim);
}

void AmiPotgo_StartCounters(void)
{
    const unsigned sim = irq_set_mask(IRQ_MASK_ALL);
    hw_chips->potgo = g_potgo | POTGORF_START;
    irq_restore_mask(sim);
}
