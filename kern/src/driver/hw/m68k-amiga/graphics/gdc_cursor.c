// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "gdc_priv.h"
#include <string.h>
#include <ext/math.h>
#include <kpi/process.h>

#define MAX_CURSOR_HEIGHT   64

static int16_t              g_hot_spot_x;   // in pixels of the cursor image
static int16_t              g_hot_spot_y;
static int16_t              g_cursor_x;     // without the hot spot
static int16_t              g_cursor_y;
static image_t* _Nonnull    g_cursor_image;
static int                  g_cursor_sprite_id;

errno_t _gdcInitCursor(void)
{
    g_cursor_sprite_id = -1;
    return _gdcCreateImage(PID_KERNELD, _gdcGetMaxSpriteWidth(), MAX_CURSOR_HEIGHT, GD_RGB_SPRITE_2, &g_cursor_image);
}

// Copies the pixels of the cursor to the cursor image. The rest of the cursor image becomes
// transparent.
static void _write_cursor_pixels(const IOHIDCursor* _Nonnull cursor)
{
    const size_t width = cursor->width;
    const size_t nbytes = (width + 7) >> 3;
    const uint8_t last_mask = 0xff << ((nbytes << 3) - width);
    gd_image_data_t data;

    _gdcGetImageData(g_cursor_image, &data);

    for (int p = 0; p < 2; p++) {
        const uint8_t* sp = cursor->planes[p];
        uint8_t* dp = data.plane[p];

        for (size_t y = 0; y < MAX_CURSOR_HEIGHT; y++) {
            size_t i = 0;

            if (y < cursor->height) {
                while (i < nbytes) {
                    dp[i] = sp[i];
                    i++;
                }
                dp[nbytes - 1] &= last_mask;
                sp += cursor->bytesPerRow;
            }
            while (i < _gdcGetImageBytesPerRow(g_cursor_image)) {
                dp[i++] = 0;
            }
            dp += data.bytesPerRow;
        }
    }
}

void gdcGetCursorConstraints(IOHIDCursorConstraints* _Nonnull cp)
{
    gd_sprite_constraints_t cons;

    gdcGetSpriteConstraints(&cons);

    memset(cp, 0, sizeof(IOHIDCursorConstraints));
    cp->minWidth = cons.minWidth;
    cp->maxWidth = cons.maxWidth;
    cp->minHeight = cons.minHeight;
    cp->maxHeight = MAX_CURSOR_HEIGHT;
    cp->xShift = cons.xShift;
    cp->yShift = cons.yShift;
    cp->pixelFormat[0] = GD_COLOR_INDEX2;
}

errno_t gdcSetCursor(const IOHIDCursor* _Nullable cursor)
{
    decl_try_err();

    if (cursor) {
        if (cursor->type != HID_STRUCTURE_TYPE_CURSOR) {
            return EINVAL;
        }
        if (cursor->width < 1 || cursor->width > _gdcGetMaxSpriteWidth()
            || cursor->height < 1 || cursor->height > MAX_CURSOR_HEIGHT
            || cursor->pixelFormat != GD_COLOR_INDEX2) {
            return EINVAL;
        }
        // The cursor image has two planes (GD_COLOR_INDEX2). Both must exist and every
        // row must be big enough
        if (cursor->planes == NULL || cursor->planes[0] == NULL || cursor->planes[1] == NULL
            || cursor->bytesPerRow < ((cursor->width + 7) >> 3)) {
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

    // The hot spot is in cursor pixels and the position is in display pixels
    const int16_t spr_x = g_cursor_x - (g_hot_spot_x << _gdcGetSpriteXShift());
    const int16_t spr_y = g_cursor_y - (g_hot_spot_y << g_cur_video_config->vSprScale);

    _gdcChangeCursor(changes, NULL, spr_x, spr_y, (flags & IOHID_CURSOR_VISIBLE) != 0);
}

void _gdcRefreshCursor(void)
{
    gdcUpdateCursor(g_cursor_x, g_cursor_y, IOHID_CURSOR_CHANGE_POSITION);
}
