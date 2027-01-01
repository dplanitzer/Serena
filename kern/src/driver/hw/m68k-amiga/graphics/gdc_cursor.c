// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <ext/math.h>
#include <kpi/process.h>

static int16_t              g_hot_spot_x;
static int16_t              g_hot_spot_y;
static int16_t              g_cursor_x;     // without the hot spot
static int16_t              g_cursor_y;
static image_t* _Nonnull    g_cursor_image;
static int                  g_cursor_sprite_id;

errno_t _gdcInitCursor(void)
{
    g_cursor_sprite_id = -1;
    return _gdcCreateImage(PID_KERNELD, HID_CURSOR_WIDTH, HID_CURSOR_HEIGHT, GD_RGB_SPRITE_2, &g_cursor_image);
}

// Copies the pixels of the cursor to the cursor image
static void _write_cursor_pixels(const IOHIDCursor* _Nonnull cursor)
{
    const uint8_t* sp0 = cursor->planes[0];
    const uint8_t* sp1 = cursor->planes[1];
    gd_image_data_t data;

    _gdcGetImageData(g_cursor_image, &data);

    uint8_t* dp0 = data.plane[0];
    uint8_t* dp1 = data.plane[1];

    for (int y = 0; y < HID_CURSOR_HEIGHT; y++) {
        *(uint16_t*)dp0 = *(const uint16_t*)sp0;
        *(uint16_t*)dp1 = *(const uint16_t*)sp1;
        sp0 += cursor->bytesPerRow;
        sp1 += cursor->bytesPerRow;
        dp0 += data.bytesPerRow;
        dp1 += data.bytesPerRow;
    }
}

errno_t gdcSetCursor(const IOHIDCursor* _Nullable cursor)
{
    decl_try_err();

    if (cursor) {
        if (cursor->type != HID_STRUCTURE_TYPE_CURSOR) {
            return EINVAL;
        }
        if (cursor->width != HID_CURSOR_WIDTH || cursor->height != HID_CURSOR_HEIGHT || cursor->pixelFormat != HID_CURSOR_PIXELFORMAT) {
            return EINVAL;
        }
        // The cursor image is 16 pixels wide and has two planes (GD_COLOR_INDEX2):
        // every row needs at least 2 bytes and both planes must exist
        if (cursor->planes == NULL || cursor->planes[0] == NULL || cursor->planes[1] == NULL
            || cursor->bytesPerRow < ((HID_CURSOR_WIDTH + 7) >> 3)) {
            return EINVAL;
        }
        if (cursor->hotSpotX < 0 || cursor->hotSpotX >= cursor->width || cursor->hotSpotY < 0 || cursor->hotSpotY >= cursor->height) {
            return EINVAL;
        }
    }


    if (cursor) {
        if (g_cursor_sprite_id < 0) {
            // Acquire the mouse cursor sprite, since we previously didn't have it
            err = gdcAcquireSprites(PID_KERNELD, MOUSE_SPRITE_PRI, 1, &g_cursor_sprite_id);
            if (err == EOK) {
                _gdcChangeCursor(CURSOR_CHANGED_IMAGE, g_cursor_image, 0, 0, false);
            }
        }


        if (err == EOK) {
            // Update the mouse cursor image and hot spot
            _write_cursor_pixels(cursor);

            if (g_hot_spot_x != cursor->hotSpotX || g_hot_spot_y != cursor->hotSpotY) {
                g_hot_spot_x = cursor->hotSpotX;
                g_hot_spot_y = cursor->hotSpotY;

                gdcUpdateCursor(g_cursor_x, g_cursor_y, IOHID_CURSOR_CHANGE_POSITION);
            }
        }
    }
    else if (g_cursor_sprite_id >= 0) {
        // 'cursor' is NULL and we got a mouse cursor -> free the sprite
        // (but keep the cursor image memory around for future requests)
        gdcReleaseSprites(PID_KERNELD, &g_cursor_sprite_id, 1);
        g_cursor_sprite_id = -1;
        g_hot_spot_x = 0;
        g_hot_spot_y = 0;
        g_cursor_x = 0;
        g_cursor_y = 0;
    }

    return err;
}

void gdcUpdateCursor(int16_t x, int16_t y, unsigned int flags)
{
    unsigned int changes = 0;

    if (g_cursor_sprite_id < 0) {
        return;
    }


    if ((flags & IOHID_CURSOR_CHANGE_VISIBILITY) != 0) {
        changes |= CURSOR_CHANGED_VISIBILITY;
    }
    if ((flags & IOHID_CURSOR_CHANGE_POSITION) != 0) {
        g_cursor_x = x;
        g_cursor_y = y;
        changes |= CURSOR_CHANGED_POSITION;
    }

    _gdcChangeCursor(changes, NULL, g_cursor_x - g_hot_spot_x, g_cursor_y - g_hot_spot_y, (flags & IOHID_CURSOR_VISIBLE) != 0);
}
