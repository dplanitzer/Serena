// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "ConsolePriv.h"
#include <assert.h>
#include <string.h>
#include <ext/math.h>
#include <gd/display.h>

// The display is interlaced if it has more lines than this
#define MAX_PAL_HEIGHT      283

#define ANSI_COLOR_COUNT    8

static const gd_rgb32_t gANSIColors[ANSI_COLOR_COUNT] = {
    0xff000000,     // Black
    0xffff0000,     // Red
    0xff00ff00,     // Green
    0xffffff00,     // Yellow
    0xff0000ff,     // Blue
    0xffff00ff,     // Magenta
    0xff00ffff,     // Cyan
    0xffffffff,     // White
};


// Initializes the video subsystem. The caller releases the resources acquired so
// far with Console_DeinitVideo() if this fails.
int Console_InitVideo(ConsoleRef _Nonnull self)
{
    gd_display_mode_t dpy_mode;

    self->dev = gdCreateMainDevice();
    if (self->dev == NULL) {
        return -1;
    }

    self->cmdbuf = gdCreateCommandBuffer(self->dev, 128);
    if (self->cmdbuf == NULL) {
        return -1;
    }


    // Get the screen buffer information
    if (gdGetDisplayInfo(self->dev, GD_DISPLAY_MODE, &dpy_mode) != 0) {
        return -1;
    }
    self->pixelsWidth = dpy_mode.width;
    self->pixelsHeight = dpy_mode.height;


    // Map the framebuffer
    self->framebuffer = gdCreateFrontBufferImage(self->dev);
    if (self->framebuffer == NULL || gdMapImage(self->framebuffer, GD_MAP_RW, &self->pixels) != 0) {
        return -1;
    }


    // Set up the colors. Someone else may have changed them
    if (gdClut(self->dev, 0, ANSI_COLOR_COUNT, gANSIColors) != 0) {
        return -1;
    }


    // Allocate the text cursor (sprite)
    self->textCursorSprite = gdAcquireSprite(self->dev, 2);
    if (self->textCursorSprite == NULL) {
        return -1;
    }

    const bool isLace = (self->pixelsHeight > MAX_PAL_HEIGHT) ? true : false;
    const void* textCursorPlanes[2];
    textCursorPlanes[0] = (isLace) ? &gBlock4x4_Plane0[0] : &gBlock4x8_Plane0[0];
    textCursorPlanes[1] = (isLace) ? &gBlock4x4_Plane0[1] : &gBlock4x8_Plane0[1];
    const int textCursorWidth = (isLace) ? gBlock4x4_Width : gBlock4x8_Width;
    const int textCursorHeight = (isLace) ? gBlock4x4_Height : gBlock4x8_Height;
    self->textCursorImage = gdCreateImage(self->dev, textCursorWidth, textCursorHeight, GD_RGB_SPRITE_2);
    if (self->textCursorImage == NULL) {
        return -1;
    }

    gdCmdBegin(self->cmdbuf);
    gdCmdWritePixels(self->cmdbuf, self->textCursorImage, textCursorPlanes, 2, GD_COLOR_INDEX2);
    gdCmdEnd(self->cmdbuf);
    if (gdSubmitCommandBuffer(self->cmdbuf, GD_TRANSFER_QUEUE) != 0) {
        return -1;
    }

    gdCmdBegin(self->cmdbuf);
    gdCmdShowSprite(self->cmdbuf, self->textCursorSprite, false);
    gdCmdBindSpriteImage(self->cmdbuf, self->textCursorSprite, self->textCursorImage);
    gdCmdEnd(self->cmdbuf);

    return gdSubmitCommandBuffer(self->cmdbuf, GD_SPRITE_QUEUE);
}

// Deinitializes the video output subsystem. Releases only the resources that
// Console_InitVideo() was able to acquire.
void Console_DeinitVideo(ConsoleRef _Nonnull self)
{
    gdReleaseSprite(self->textCursorSprite);
    gdDestroyImage(self->textCursorImage);
    if (self->framebuffer) {
        gdUnmapImage(self->framebuffer);
        gdDestroyImage(self->framebuffer);
    }
    gdDestroyCommandBuffer(self->cmdbuf);
    gdDestroyDevice(self->dev);

    self->textCursorSprite = NULL;
    self->textCursorImage = NULL;
    self->framebuffer = NULL;
    self->cmdbuf = NULL;
    self->dev = NULL;
}


// Sets the console's foreground color to the given color
void Console_SetForegroundColor(ConsoleRef _Nonnull self, Color color)
{
    assert(color.tag == kColorType_Index);
    self->foregroundColor = color;

    // Sync up the sprite color registers with the selected foreground color
    gd_rgb32_t clr[8];
    clr[0] = 0xff000000;    //XXX for mouse cursor
    clr[1] = 0xffffffff;
    clr[2] = 0xff000000;
    clr[3] = 0xff000000;
    
    clr[4] = 0xff000000;
    clr[5] = gANSIColors[color.u.index];
    clr[6] = clr[5];
    clr[7] = clr[5];

    (void)gdClut(self->dev, 16, 8, clr);
}

// Sets the console's background color to the given color
void Console_SetBackgroundColor(ConsoleRef _Nonnull self, Color color)
{
    assert(color.tag == kColorType_Index);
    self->backgroundColor = color;
}


bool Console_IsTextCursorBlinking(ConsoleRef _Nonnull self)
{
    return (self->flags.isTextCursorVisible && self->flags.isTextCursorBlinkerEnabled) ? true : false;
}

void Console_BlinkTextCursor(ConsoleRef _Nonnull self)
{
    if (Console_IsTextCursorBlinking(self)) {
        self->flags.isTextCursorOn = !self->flags.isTextCursorOn;

        gdCmdBegin(self->cmdbuf);
        gdCmdShowSprite(self->cmdbuf, self->textCursorSprite, self->flags.isTextCursorOn);
        gdCmdEnd(self->cmdbuf);
        (void)gdSubmitCommandBuffer(self->cmdbuf, GD_SPRITE_QUEUE);
    }
}

// Invoked at the end of a write():
// - show/hide text cursor based on current visibility state
// - move the text cursor to the current position and make sure that it is on if
//   it is supposed to be visible
void Console_UpdateCursorVisuals(ConsoleRef _Nonnull self)
{
    const bool isOn = self->flags.isTextCursorVisible;

    if (!isOn && !self->flags.isTextCursorOn) {
        return;
    }

    gdCmdBegin(self->cmdbuf);
    if (isOn) {
        gdCmdMoveSprite(self->cmdbuf, self->textCursorSprite, self->x * self->characterWidth, self->y * self->lineHeight);
    }
    if (isOn != self->flags.isTextCursorOn) {
        self->flags.isTextCursorOn = isOn;
        gdCmdShowSprite(self->cmdbuf, self->textCursorSprite, isOn);
    }
    gdCmdEnd(self->cmdbuf);
    (void)gdSubmitCommandBuffer(self->cmdbuf, GD_SPRITE_QUEUE);
}

static void Console_DrawGlyph(ConsoleRef _Nonnull self, const char* _Nonnull gp, int xc, int yc, const Color* _Nonnull fgColor, const Color* _Nonnull bgColor)
{
    for (size_t p = 0; p < self->pixels.planeCount; p++) {
        const int_fast8_t fgOne = fgColor->u.index & (1 << p);
        const int_fast8_t bgOne = bgColor->u.index & (1 << p);
        register const size_t bytesPerRow = self->pixels.bytesPerRow;
        register const char* sp = gp;
        register uint8_t* dp = (uint8_t*)self->pixels.plane[p] + (yc << 3) * bytesPerRow + xc;

        if (fgOne && !bgOne) {
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
            *dp = *sp++;    dp += bytesPerRow;
        }
        else if (!fgOne && bgOne) {
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
            *dp = ~(*sp++); dp += bytesPerRow;
        }
        else if(fgOne && bgOne) {
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
            *dp = 0xff;     dp += bytesPerRow;
        }
        else {
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
            *dp = 0x00;     dp += bytesPerRow;
        }
    }
}

void Console_DrawChar(ConsoleRef _Nonnull self, uint32_t ch, int xc, int yc)
{
    const int maxX = self->pixelsWidth >> 3;
    const int maxY = self->pixelsHeight >> 3;
    
    if (xc >= 0 && yc >= 0 && xc < maxX && yc < maxY) {
        if (self->characterRendition.isHidden) {
            ch = ' ';
        }

        const Color* fgColor = (self->characterRendition.isReverse) ? &self->backgroundColor : &self->foregroundColor;
        const Color* bgColor = (self->characterRendition.isReverse) ? &self->foregroundColor : &self->backgroundColor;
        const char* gp = Font_GetGlyph(self->g[self->gl], ch);

        Console_DrawGlyph(self, gp, xc, yc, fgColor, bgColor);
    }
}

// Copies the content of 'srcRect' to 'dstLoc'. Does not change the cursor
// position.
void Console_CopyRect(ConsoleRef _Nonnull self, Rect srcRect, Point dstLoc)
{
    Rect src_r = Rect_Intersection(srcRect, self->bounds);
    Rect dst_r = Rect_Intersection(Rect_Make(dstLoc.x, dstLoc.y, dstLoc.x + Rect_GetWidth(srcRect), dstLoc.y + Rect_GetHeight(srcRect)), self->bounds);
    int xOffset = dst_r.left - src_r.left;
    int yOffset = dst_r.top - src_r.top;
    const size_t rowbytes = self->pixels.bytesPerRow;

    // Note that a clipped rectangle may end up with a negative width or height
    if (Rect_IsEmpty(src_r) || Rect_IsEmpty(dst_r) || (xOffset == 0 && yOffset == 0)) {
        return;
    }

    src_r.left <<= 3;
    src_r.right <<= 3;
    src_r.top <<= 3;
    src_r.bottom <<= 3;

    dst_r.left <<= 3;
    dst_r.right <<= 3;
    dst_r.top <<= 3;
    dst_r.bottom <<= 3;

    xOffset <<= 3;
    yOffset <<= 3;

    // Copy the rows bottom up if they move down. Otherwise a row would be
    // overwritten before it is copied if source and destination overlap
    const int dst_y0 = (yOffset > 0) ? dst_r.bottom - 1 : dst_r.top;
    const int dst_y1 = (yOffset > 0) ? dst_r.top - 1 : dst_r.bottom;
    const int dst_dy = (yOffset > 0) ? -1 : 1;

    for(size_t p = 0; p < self->pixels.planeCount; p++) {
        for (int dst_y = dst_y0; dst_y != dst_y1; dst_y += dst_dy) {
            const int src_y = dst_y - yOffset;

            if (src_y < src_r.top || src_y >= src_r.bottom) {
                continue;
            }

            const int src_lx = __max(dst_r.left - xOffset, src_r.left);
            const int src_rx = __min(dst_r.right - xOffset, src_r.right);
            const int src_w = (src_rx - src_lx) >> 3;
            const int dst_w = (dst_r.right - dst_r.left) >> 3;
            const int w = __min(src_w, dst_w);

            if (w <= 0) {
                continue;
            }
            const uint8_t* sp = (const uint8_t*)self->pixels.plane[p] + src_y * rowbytes + (src_lx >> 3);
            uint8_t* dp = (uint8_t*)self->pixels.plane[p] + dst_y * rowbytes + (dst_r.left >> 3);

            memmove(dp, sp, w);
        }
    }
}

// Fills the content of 'rect' with the character 'ch'. Does not change the
// cursor position.
void Console_FillRect(ConsoleRef _Nonnull self, Rect rect, char ch)
{
    if (ch < 32 || ch == 127) {
        return;
    }


    // Erased cells use the current background color, but never the reverse
    // video attribute (VT100/xterm behavior). Scrolling, ED, EL, DCH, etc. all
    // erase with this function
    const Color* bgColor = &self->backgroundColor;
    Rect r = Rect_Intersection(rect, self->bounds);

    // Note that a clipped rectangle may end up with a negative width or height
    if (Rect_IsEmpty(r)) {
        return;
    }

    if (ch == ' ') {
        const size_t rowbytes = self->pixels.bytesPerRow;

        r.left <<= 3;
        r.right <<= 3;
        r.top <<= 3;
        r.bottom <<= 3;

        for (size_t p = 0; p < self->pixels.planeCount; p++) {
            const int bgOne = (bgColor->u.index & (1 << p)) ? 0xff : 0;
            const size_t w = (r.right - r.left) >> 3;
            uint8_t* lp = (uint8_t*)self->pixels.plane[p] + r.top * rowbytes + (r.left >> 3);

            for (int y = r.top; y < r.bottom; y++) {
                memset(lp, bgOne, w);
                lp += rowbytes;
            }
        }

        return;
    }

    const Color* fgColor = &self->foregroundColor;
    const char* gp = Font_GetGlyph(self->g[self->gl], (unsigned char)ch);

    for (int y = r.top; y < r.bottom; y++) {
        for (int x = r.left; x < r.right; x++) {
            Console_DrawGlyph(self, gp, x, y, fgColor, bgColor);
        }
    }
}
