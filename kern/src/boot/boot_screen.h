// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef boot_screen_h
#define boot_screen_h

#include <stdint.h>
#include <stddef.h>
#include <kern/errno.h>
#include <kpi/gd_core.h>
#include <kobj/AnyRefs.h>

typedef struct bt_screen {
    AGADriverRef _Nullable  drv;
    size_t                  width;
    size_t                  height;
    gd_image_data_t         mp;
} bt_screen_t;

typedef struct bt_icon {
    const uint16_t * _Nonnull   pixels;
    int16_t                     width;
    int16_t                     height;
} bt_icon_t;


extern errno_t bt_open(bt_screen_t* _Nonnull bscr);
// Gives up the display. The content of the boot screen stays visible until someone
// else draws something. Safe to call more than once.
extern void bt_close(bt_screen_t* _Nonnull bscr);

extern void bt_drawicon(const bt_screen_t* _Restrict _Nonnull bscr, const bt_icon_t* _Restrict _Nonnull icp);


extern const bt_icon_t g_icon_serena;
#ifdef BOOT_FROM_ROM
extern const bt_icon_t g_icon_floppy;
#endif

#endif /* boot_screen_h */
