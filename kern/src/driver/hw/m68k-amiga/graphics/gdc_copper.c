// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <hal/irq.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <kern/kernlib.h>
#include <sched/sem.h>

// There is one Copper program per display mode. It is replaced when the display mode
// changes. Everything else is done by editing the running program in place. See
// gdc_vbl.c.

copper_prog_t _Nullable         g_copper_running_prog;
static copper_prog_t _Nullable  g_copper_ready_prog;
static copper_prog_t _Nullable  g_copper_retired_prog;  // list
static sem_t                    g_copper_notify_sem;
static bool                     g_is_vbl_running;


void _gdcInitCopper(void)
{
    sem_init(&g_copper_notify_sem, 0);
}

void copper_switch_prog(copper_prog_t _Nonnull prog)
{
    // There is no other program waiting because we don't return before the program
    // is running and the caller holds the gdc lock
    const unsigned sim = irq_disable();
    prog->state = COP_STATE_READY;
    g_copper_ready_prog = prog;
    irq_restore(sim);


    if (!g_is_vbl_running) {
        g_is_vbl_running = true;
        _gdcStartVbl();
    }


    while (prog->state == COP_STATE_READY) {
        sem_timedwait(&g_copper_notify_sem, &NANOTIME_INF);
    }
}

// Switches to the scheduled Copper program
static void copper_csw(void)
{
    register copper_prog_t prog = g_copper_ready_prog;

    // Turn off the Copper and raster DMA. The new program is responsible for turning
    // the raster DMA on.
    hw_chips->dmacon = DMACONF_COPEN | DMACONF_BPLEN | DMACONF_SPREN;


    // Retire the currently running program. There is none if this is the first
    // program that we run
    if (g_copper_running_prog) {
        g_copper_running_prog->state = COP_STATE_RETIRED;
        g_copper_running_prog->next = g_copper_retired_prog;
        g_copper_retired_prog = g_copper_running_prog;
    }


    // The colors and sprites may have changed since the program was compiled
    copper_prog_sync(prog);

    prog->state = COP_STATE_RUNNING;
    g_copper_running_prog = prog;
    g_copper_ready_prog = NULL;
    g_cur_video_config = prog->video_config;
}

// Called at the vertical blank interrupt. Switches to the scheduled program if there is
// one and starts the Copper program for the current field (odd or even). Returns true if
// the program was switched.
bool copper_run_field(void)
{
    const bool doSwitch = (g_copper_ready_prog != NULL);

    if (doSwitch) {
        copper_csw();
    }


    // The Copper restarts a non-interlaced program on its own. Which program to run in
    // interlaced mode depends on whether the current field is the even or the odd one
    register copper_prog_t prog = g_copper_running_prog;

    if (doSwitch || prog->even_entry) {
        const uint16_t isLongFrame = hw_chips->vposr & 0x8000;

        hw_chips->cop1lc = (isLongFrame || prog->even_entry == NULL) ? prog->odd_entry : prog->even_entry;
        hw_chips->copjmp1 = 0;
    }

    if (doSwitch) {
        hw_chips->dmacon = DMACONF_SETCLR | DMACONF_COPEN | DMACONF_DMAEN;
        sem_post(&g_copper_notify_sem);
    }

    return doSwitch;
}

// Frees all programs that are no longer running
void _gdcFreeRetiredCopperProgs(void)
{
    const unsigned sim = irq_disable();
    copper_prog_t prog = g_copper_retired_prog;

    g_copper_retired_prog = NULL;
    irq_restore(sim);

    while (prog) {
        copper_prog_t next = prog->next;

        copper_prog_destroy(prog);
        prog = next;
    }
}
