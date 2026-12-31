// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "AmiPotgo.h"
#include <assert.h>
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

// Starts the proportional counters on every vertical blank while they are in use
static irq_handler_t    g_counters_handler;
static int              g_counters_use_count;


void AmiPotgo_SetPortMode(int port, int mode)
{
    const uint16_t portBits = (port == 0) ? POTGO_PORT0_BITS : POTGO_PORT1_BITS;

    // Mask IRQs to make the shadow update and the register write atomic with
    // respect to other port drivers
    const unsigned sim = irq_disable();
    if (mode == kAmiPotgo_Analog) {
        g_potgo &= ~portBits;
    }
    else {
        g_potgo |= portBits;
    }
    hw_chips->potgo = g_potgo;
    irq_restore(sim);
}

// Vertical blank interrupt handler. Resets the proportional counters of both ports
// and starts the measurement for the next frame.
static void _start_counters(void* _Nullable ignore)
{
    hw_chips->potgo = g_potgo | POTGORF_START;
}

void AmiPotgo_AcquireCounters(void)
{
    const unsigned sim = irq_disable();
    g_counters_use_count++;

    if (g_counters_use_count == 1) {
        // Has to run after the handlers of the input devices
        g_counters_handler.id = IRQ_ID_VBLANK;
        g_counters_handler.priority = IRQ_PRI_HIGHEST + 12;
        g_counters_handler.enabled = true;
        g_counters_handler.func = _start_counters;
        g_counters_handler.arg = NULL;

        // The vertical blank interrupt source is shared. It's never turned off again
        irq_add_handler(&g_counters_handler);
        irq_enable_src(IRQ_ID_VBLANK);
    }
    irq_restore(sim);
}

void AmiPotgo_ReleaseCounters(void)
{
    const unsigned sim = irq_disable();
    assert(g_counters_use_count > 0);
    g_counters_use_count--;

    if (g_counters_use_count == 0) {
        irq_remove_handler(&g_counters_handler);
    }
    irq_restore(sim);
}
