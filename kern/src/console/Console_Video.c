// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "ConsolePriv.h"
#include <assert.h>
#include <string.h>
#include <driver/IOGraphicsDriver.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <hal/hw/m68k-amiga/chipset.h>

#define ANSI_COLOR_COUNT    8

static void Console_OnTextCursorBlink(CursorTimer* _Nonnull timer);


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


// Maps the framebuffer and acquires the text cursor sprite. The text cursor is
// hidden. Acquires nothing if an error occurs.
errno_t Console_AcquireDisplay_Locked(ConsoleRef _Nonnull self)
{
    decl_try_err();
    gd_display_mode_t dpy_mode;

    // Get the screen buffer information
    IOGraphicsDriver_GetDisplayInfo(self->drv, GD_DISPLAY_MODE, &dpy_mode);
    self->pixelsWidth = dpy_mode.width;
    self->pixelsHeight = dpy_mode.height;


    // Map the console framebuffer
    try(IOGraphicsDriver_MapImage(self->drv, GD_FRONT_BUFFER, GD_MAP_RW, &self->pixels));
    self->flags.hasFramebufferMapping = true;


    // Allocate the text cursor (sprite)
    try(IOGraphicsDriver_AcquireSprites(self->drv, 2, 1, &self->textCursorSpriteId));
    self->flags.hasTextCursorSprite = true;

    void* ip = self->cmdbuf.addr;
    ip = gdCmdShowSprite(ip, self->textCursorSpriteId, 0);
    ip = gdCmdBindSpriteImage(ip, self->textCursorSpriteId, self->textCursorBufferId);
    ip = gdCmdEnd(ip);

    try(IOGraphicsDriver_SubmitCommandBuffer(self->drv, GD_SPRITE_QUEUE, self->cmdbuf.id));

    return EOK;

catch:
    Console_ReleaseDisplay_Locked(self);
    return err;
}

void Console_ReleaseDisplay_Locked(ConsoleRef _Nonnull self)
{
    if (self->flags.hasTextCursorSprite) {
        void* ip = self->cmdbuf.addr;
        ip = gdCmdShowSprite(ip, self->textCursorSpriteId, false);
        ip = gdCmdEnd(ip);
        IOGraphicsDriver_SubmitCommandBuffer(self->drv, GD_SPRITE_QUEUE, self->cmdbuf.id);

        IOGraphicsDriver_ReleaseSprites(self->drv, &self->textCursorSpriteId, 1);
        self->flags.hasTextCursorSprite = false;
        self->flags.isTextCursorOn = false;
    }
    if (self->flags.hasFramebufferMapping) {
        IOGraphicsDriver_UnmapImage(self->drv, GD_FRONT_BUFFER);
        self->flags.hasFramebufferMapping = false;
    }
}


// Initializes the video subsystem
errno_t Console_InitVideo(ConsoleRef _Nonnull self)
{
    decl_try_err();
    gd_display_mode_t dpy_mode;

    // Initialize the text cursor timer first, so that Console_DeinitVideo()
    // can always cancel it
    self->textCursorTimer.item = KDISPATCH_ITEM_INIT((kdispatch_item_func_t)Console_OnTextCursorBlink, NULL);
    self->textCursorTimer.console = self;
    nanotime_from_ms(&self->textCursorTimer.blinkInterval, 500);


    try(IOGraphicsDriver_CreateCommandBuffer(self->drv, 128, &self->cmdbuf));
    self->flags.hasCommandBuffer = true;


    // Get the screen buffer information
    IOGraphicsDriver_GetDisplayInfo(self->drv, GD_DISPLAY_MODE, &dpy_mode);
    self->pixelsWidth = dpy_mode.width;
    self->pixelsHeight = dpy_mode.height;


    // Clear the framebuffer
    void* ip = self->cmdbuf.addr;
    ip = gdCmdClearPixels(ip, GD_FRONT_BUFFER);
    ip = gdCmdEnd(ip);

    try(IOGraphicsDriver_SubmitCommandBuffer(self->drv, GD_BLIT_QUEUE, self->cmdbuf.id));


    // Create the text cursor image
    self->flags.isTextCursorVisible = false;
    const bool isLace = (self->pixelsHeight > MAX_PAL_HEIGHT) ? true : false;
    const uint16_t* textCursorPlanes[2];
    textCursorPlanes[0] = (isLace) ? &gBlock4x4_Plane0[0] : &gBlock4x8_Plane0[0];
    textCursorPlanes[1] = (isLace) ? &gBlock4x4_Plane0[1] : &gBlock4x8_Plane0[1];
    const int textCursorWidth = (isLace) ? gBlock4x4_Width : gBlock4x8_Width;
    const int textCursorHeight = (isLace) ? gBlock4x4_Height : gBlock4x8_Height;
    try(IOGraphicsDriver_CreateImage(self->drv, textCursorWidth, textCursorHeight, GD_RGB_SPRITE_2, &self->textCursorBufferId));
    self->flags.hasTextCursorImage = true;

    ip = self->cmdbuf.addr;
    ip = gdCmdWritePixels(ip, self->textCursorBufferId, (void**)textCursorPlanes, 2, GD_COLOR_INDEX2);
    ip = gdCmdEnd(ip);

    try(IOGraphicsDriver_SubmitCommandBuffer(self->drv, GD_TRANSFER_QUEUE, self->cmdbuf.id));


    try(Console_AcquireDisplay_Locked(self));

catch:
    // The caller releases the resources acquired so far with Console_DeinitVideo()
    return err;
}

// Deinitializes the video output subsystem. Releases only the graphics driver
// resources that Console_InitVideo() was able to acquire. The dispatch queue
// must still exist if the text cursor timer may be armed.
void Console_DeinitVideo(ConsoleRef _Nonnull self)
{
    if (self->dq) {
        kdispatch_cancel_item(self->dq, &self->textCursorTimer.item);
        self->flags.isTextCursorBlinkerActive = false;
    }

    if (self->drv == NULL) {
        return;
    }

    //XXX just close the driver fd once the console is in user space. Will automatically free all driver resources
    Console_ReleaseDisplay_Locked(self);
    if (self->flags.hasTextCursorImage) {
        IOGraphicsDriver_DestroyImage(self->drv, self->textCursorBufferId);
        self->flags.hasTextCursorImage = false;
    }
    if (self->flags.hasCommandBuffer) {
        IOGraphicsDriver_DestroyCommandBuffer(self->drv, self->cmdbuf.id);
        self->flags.hasCommandBuffer = false;
    }
}


// Sets the console's foreground color to the given color
void Console_SetForegroundColor_Locked(ConsoleRef _Nonnull self, Color color)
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

    IOGraphicsDriver_Clut(self->drv, 16, 8, clr);
}

// Sets the console's background color to the given color
void Console_SetBackgroundColor_Locked(ConsoleRef _Nonnull self, Color color)
{
    assert(color.tag == kColorType_Index);
    self->backgroundColor = color;
}


// Runs on the console dispatch queue every blink interval once the blink timer
// is armed. Only blinks the cursor if it is visible and blinking is enabled.
// Visibility changes are handled by Console_UpdateCursorVisuals_Locked().
static void Console_OnTextCursorBlink(CursorTimer* _Nonnull timer)
{
    ConsoleRef self = timer->console;

    mtx_lock(&self->mtx);
    if (self->displayState == kDisplayState_Active && self->flags.isTextCursorVisible && self->flags.isTextCursorBlinkerEnabled) {
        if (self->flags.isTextCursorBlinkSkip) {
            // A write happened since the last tick: keep the cursor on
            self->flags.isTextCursorBlinkSkip = false;
        }
        else {
            self->flags.isTextCursorOn = !self->flags.isTextCursorOn;

            void* ip = self->cmdbuf.addr;
            ip = gdCmdShowSprite(ip, self->textCursorSpriteId, self->flags.isTextCursorOn);
            ip = gdCmdEnd(ip);

            IOGraphicsDriver_SubmitCommandBuffer(self->drv, GD_SPRITE_QUEUE, self->cmdbuf.id);
        }
    }
    mtx_unlock(&self->mtx);
}


// Invoked at the end of a write():
// - show/hide text cursor based on current visibility state
// - make sure the text cursor is on (and stays on for at least one blink
//   interval) if it is supposed to be visible
// - arm the text cursor blink timer if it isn't armed yet
// Note that the blink timer is never cancelled and re-armed here: a cancel
// while the blink callback waits for the console lock would make the re-arm
// fail with EBUSY and the cursor would stop blinking.
void Console_UpdateCursorVisuals_Locked(ConsoleRef _Nonnull self)
{
    void* ip = NULL;

    if (self->flags.isTextCursorVisible) {
        ip = gdCmdMoveSprite(self->cmdbuf.addr, self->textCursorSpriteId, self->x * self->characterWidth, self->y * self->lineHeight);

        if (!self->flags.isTextCursorOn) {
            self->flags.isTextCursorOn = true;
            ip = gdCmdShowSprite(ip, self->textCursorSpriteId, true);
        }
        self->flags.isTextCursorBlinkSkip = true;


        if (self->flags.isTextCursorBlinkerEnabled && !self->flags.isTextCursorBlinkerActive) {
            // Tried again on the next write if this fails
            if (kdispatch_item_repeating(self->dq, 0, &self->textCursorTimer.blinkInterval, &self->textCursorTimer.blinkInterval, &self->textCursorTimer.item) == EOK) {
                self->flags.isTextCursorBlinkerActive = true;
            }
        }
    }
    else if (self->flags.isTextCursorOn) {
        self->flags.isTextCursorOn = false;
        ip = gdCmdShowSprite(self->cmdbuf.addr, self->textCursorSpriteId, false);
    }

    if (ip) {
        gdCmdEnd(ip);
        IOGraphicsDriver_SubmitCommandBuffer(self->drv, GD_SPRITE_QUEUE, self->cmdbuf.id);
    }
}

static void Console_DrawGlyph_Locked(ConsoleRef _Nonnull self, const char* _Nonnull gp, int xc, int yc, const Color* _Nonnull fgColor, const Color* _Nonnull bgColor)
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

void Console_DrawChar_Locked(ConsoleRef _Nonnull self, uint32_t ch, int xc, int yc)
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

        Console_DrawGlyph_Locked(self, gp, xc, yc, fgColor, bgColor);
    }
}

// Copies the content of 'srcRect' to 'dstLoc'. Does not change the cursor
// position.
void Console_CopyRect_Locked(ConsoleRef _Nonnull self, Rect srcRect, Point dstLoc)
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
void Console_FillRect_Locked(ConsoleRef _Nonnull self, Rect rect, char ch)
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
            Console_DrawGlyph_Locked(self, gp, x, y, fgColor, bgColor);
        }
    }
}
