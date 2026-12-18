//
//  boot_screen.c
//  kernel
//
//  Created by Dietmar Planitzer on 3/11/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "boot_screen.h"
#include <ext/math.h>
#include <driver/IOGraphicsDriver.h>
#include <driver/IORegistry.h>
#include <hal/hw/m68k-amiga/chipset.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <string.h>

IOCATS_DEF(g_fb_cats, IOVID_FB);


errno_t bt_open(bt_screen_t* _Nonnull bscr)
{
    decl_try_err();
    AGADriverRef drv = NULL;
    gd_display_mode_t dpy_mode;

    memset(bscr, 0, sizeof(bt_screen_t));
    try(IORegistry_OpenBestMatch(gIORegistry, g_fb_cats, O_RDWR, (IODriverRef*)&drv));



    IOGraphicsDriver_GetDisplayInfo(drv, GD_DISPLAY_MODE, &dpy_mode);

    err = IOGraphicsDriver_MapImage(drv, GD_FRONT_BUFFER, GD_MAP_RW, &bscr->mp);
    if (err != EOK) {
        // No boot screen. bscr->drv stays NULL, so that bt_drawicon() and
        // bt_close() do nothing
        IODriver_Close(drv);
        Object_Release(drv);
        memset(bscr, 0, sizeof(bt_screen_t));
        return err;
    }

    bscr->width = dpy_mode.width;
    bscr->height = dpy_mode.height;
    bscr->drv = drv;


    // Draw the boot logo
    bt_drawicon(bscr, &g_icon_serena);

catch:
    return err;
}

void bt_drawicon(const bt_screen_t* _Restrict _Nonnull bscr, const bt_icon_t* _Restrict _Nonnull icp)
{
    if (bscr->drv == NULL) {
        return;
    }

    const size_t w = icp->width;
    const size_t h = icp->height;
    const size_t dbpr = bscr->mp.bytesPerRow;
    const uint8_t* sp = (const uint8_t*)icp->pixels;
    const size_t sbpr = w >> 3;
    const size_t planeCount = __min(bscr->mp.planeCount, (size_t)3);

    // The icon has to fit on the screen
    if (w > bscr->width || h > bscr->height) {
        return;
    }

    const size_t xb = ((bscr->width - w) >> 3) >> 1;
    const size_t yb = (bscr->height - h) >> 1;

    if (xb + sbpr > dbpr) {
        return;
    }

    for (size_t i = 0; i < planeCount; i++) {
        uint8_t* dp = bscr->mp.plane[i];

        for (size_t y = 0; y < h; y++) {
            memcpy(dp + (y + yb) * dbpr + xb, sp + y * sbpr, sbpr);
        }
    }
}

void bt_close(bt_screen_t* _Nonnull bscr)
{
    // Remove the screen and turn video off again
    if (bscr->drv) {
        IOGraphicsDriver_UnmapImage(bscr->drv, GD_FRONT_BUFFER);

        IODriver_Close(bscr->drv);
        Object_Release(bscr->drv);
        bscr->drv = NULL;
    }
}
