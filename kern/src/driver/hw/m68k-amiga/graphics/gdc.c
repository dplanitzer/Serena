// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <driver/IOLib.h>
#include <kern/kalloc.h>

mtx_t   gdc_mtx;
bool    g_light_pen_enabled;
bool    g_is_aga;

vcpu_t _Nonnull         g_gdc_vp;
static struct waitqueue g_gdc_wq;

// Initial colors
#define ANSI_COLOR_COUNT    8
static const uint16_t ansi_clrs[ANSI_COLOR_COUNT] = {
    0x000,      // Black
    0xf00,      // Red
    0x0f0,      // Green
    0xff0,      // Yellow
    0x00f,      // Blue
    0xf0f,      // Magenta
    0x0ff,      // Cyan
    0xfff,      // White
};


// Cleans up after the interrupt handlers
static void _gdc_vcpu(void* _Nullable arg)
{
    for (;;) {
        vcpu_sigwait(&g_gdc_wq, sig_bit(SIG_RETIRE), 0, TICKS_MAX, NULL);

        gdcLock();
        _gdcRetire();
        gdcUnlock();
    }
}

errno_t gdcInit(void)
{
    decl_try_err();

    mtx_init(&gdc_mtx);
    g_is_aga = chipset_is_aga();


    // Create a null sprite
    try(kalloc_options(sizeof(uint16_t) * 6, KALLOC_OPTION_UNIFIED, (void**)&g_null_sprite_data));
    g_null_sprite_data[0] = 0x1905;
    g_null_sprite_data[1] = 0x1a00;
    g_null_sprite_data[2] = 0;
    g_null_sprite_data[3] = 0;
    g_null_sprite_data[4] = 0;
    g_null_sprite_data[5] = 0;

    for (int i = 0; i < SPRITE_COUNT; i++) {
        g_sprite[i].isVisible = true;
        g_sprite[i].id = i;
    }


    g_clut_size = (g_is_aga) ? 256 : 32;
    for (int i = 0; i < ANSI_COLOR_COUNT; i++) {
        // 0x0 -> 0x00, 0xf -> 0xff
        g_clut[i].hi = ansi_clrs[i];
        g_clut[i].lo = ansi_clrs[i];
    }
    _gdcWriteColors(0, g_clut_size);


    wq_init(&g_gdc_wq);
    try(IOAcquireVirtualProcessor(_gdc_vcpu, NULL, VCPU_QOS_URGENT, VCPU_PRI_NORMAL, IO_ACQUIRE_RESUMED, &g_gdc_vp));
    _gdcInitCopper();
    _gdcInitBlitter();


    // Allocate the cursor image buffer
    try(_gdcInitCursor());
    

    // Initialize the boot display
    gd_display_mode_t mode;

    if (chipset_is_ntsc()) {
        mode.width = 640;
        mode.height = 200;
        mode.refreshRate = 60;
        
        //mode.width = 640;
        //mode.height = 400;
        //mode.refreshRate = 30;
    } else {
        mode.width = 640;
        mode.height = 256;
        mode.refreshRate = 50;

        //mode.width = 640;
        //mode.height = 512;
        //mode.refreshRate = 25;
    }
    mode.pixelFormat = GD_COLOR_INDEX3;

    try(gdcDisplayMode(&mode, NULL, GD_APPLY));

catch:
    return err;
}
