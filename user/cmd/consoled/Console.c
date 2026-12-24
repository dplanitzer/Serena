// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "ConsolePriv.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <ext/math.h>
#include <serena/fd.h>


ConsoleRef _Nullable Console_Create(int term_fd)
{
    ConsoleRef self = calloc(1, sizeof(struct Console));

    if (self == NULL) {
        return NULL;
    }

    self->term_fd = term_fd;
    self->compatibilityMode = kCompatibilityMode_ANSI;
    __utf8_state_init(&self->utf8);


    // Initialize the ANSI escape sequence parser
    vtparser_init(&self->vtparser, (vt52parse_callback_t)Console_VT52_ParseByte, (vt500parse_callback_t)Console_VT100_ParseByte, self);


    // Initialize the video subsystem and reset the console to the default
    // configuration
    if (Console_InitVideo(self) != 0 || Console_ResetState(self) != 0) {
        Console_Destroy(self);
        return NULL;
    }

    Console_ClearScreen(self, kClearScreenMode_WholeAndScrollback);
    Console_UpdateCursorVisuals(self);

    return self;
}

// Note that this may be called on a partially initialized console if
// Console_Create() fails.
void Console_Destroy(ConsoleRef _Nullable self)
{
    if (self) {
        Console_DeinitVideo(self);
        TabStops_Deinit(&self->hTabStops);
        free(self);
    }
}

// Returns 0 on success and -1 with errno set on failure. Everything but the tab
// stops is reset if this fails.
int Console_ResetState(ConsoleRef _Nonnull self)
{
    self->gl = kCharacterSet_G0;
    self->gl_ss23 = -1;
    self->g[kCharacterSet_G0] = &kFont_VT100_US;
    self->g[kCharacterSet_G1] = &kFont_VT100_UK;
    self->g[kCharacterSet_G2] = &kFont_VT100_UK;
    self->g[kCharacterSet_G3] = &kFont_VT100_LDCS;

    self->lineHeight = Font_GetFontHeight(self->g[kCharacterSet_G0]);
    self->characterWidth = Font_GetFontWidth(self->g[kCharacterSet_G0]);

    self->bounds = Rect_Make(0, 0, self->pixelsWidth / self->characterWidth, self->pixelsHeight / self->lineHeight);

    Console_ResetCharacterAttributes(self);
    Console_MoveCursorTo(self, 0, 0);

    // The saved cursor state must always be valid, since a restore (DECRC)
    // may come before any save (DECSC)
    Console_SaveCursorState(self);

    self->flags.isTextCursorBlinkerEnabled = true;
    self->flags.isTextCursorVisible = true;
    self->flags.isAutoWrapEnabled = true;
    self->flags.isInsertionMode = false;

    // Keep the old tab stops if we can't allocate the new ones
    TabStops newTabStops;
    if (TabStops_Init(&newTabStops, __max(Rect_GetWidth(self->bounds) / 8, 0), 8) != 0) {
        return -1;
    }
    TabStops_Deinit(&self->hTabStops);
    self->hTabStops = newTabStops;
    
    return 0;
}

void Console_ResetCharacterAttributes(ConsoleRef _Nonnull self)
{
    Console_SetDefaultForegroundColor(self);
    Console_SetDefaultBackgroundColor(self);
    self->characterRendition.isBold = 0;
    self->characterRendition.isDimmed = 0;
    self->characterRendition.isItalic = 0;
    self->characterRendition.isUnderlined = 0;
    self->characterRendition.isBlink = 0;
    self->characterRendition.isReverse = 0;
    self->characterRendition.isHidden = 0;
    self->characterRendition.isStrikethrough = 0;
}

// Switches the console to the given compatibility mode
void Console_SetCompatibilityMode(ConsoleRef _Nonnull self, CompatibilityMode mode)
{
    vtparser_mode_t vtmode;

    switch (mode) {
        case kCompatibilityMode_VT52:
            vtmode = VTPARSER_MODE_VT52;
            self->flags.isInsertionMode = false;
            self->flags.isAutoWrapEnabled = false;
            break;

        case kCompatibilityMode_VT52_AtariExtensions:
            vtmode = VTPARSER_MODE_VT52_ATARI;
            self->flags.isInsertionMode = false;
            self->flags.isAutoWrapEnabled = false;
            break;

        case kCompatibilityMode_VT100:
            vtmode = VTPARSER_MODE_VT100;
            break;

        default:
            abort();
            break;
    }

    vtparser_set_mode(&self->vtparser, vtmode);
    self->compatibilityMode = mode;

    self->gl = kCharacterSet_G0;
    self->gl_ss23 = -1;
}

// Scrolls the content of the console screen. 'clipRect' defines a viewport
// through which a virtual document is visible. This viewport is scrolled by
// 'dX' / 'dY' character cells. Positive values move the viewport down/right
// (and scroll the virtual document up/left) and negative values move the
// viewport up/left (and scroll the virtual document down/right).
static void Console_ScrollBy(ConsoleRef _Nonnull self, int dX, int dY)
{
    const Rect clipRect = self->bounds;
    const int absDx = __abs(dX), absDy = __abs(dY);

    if (absDx < Rect_GetWidth(clipRect) && absDy < Rect_GetHeight(clipRect)) {
        if (absDx > 0 || absDy > 0) {
            Rect copyRect;
            Point dstLoc;

            copyRect.left = (dX < 0) ? clipRect.left : clipRect.left + absDx;
            copyRect.top = (dY < 0) ? clipRect.top : clipRect.top + absDy;
            copyRect.right = (dX < 0) ? clipRect.right - absDx : clipRect.right;
            copyRect.bottom = (dY < 0) ? clipRect.bottom - absDy : clipRect.bottom;

            dstLoc.x = (dX < 0) ? clipRect.left + absDx : clipRect.left;
            dstLoc.y = (dY < 0) ? clipRect.top + absDy : clipRect.top;

            Console_CopyRect(self, copyRect, dstLoc);
        }


        if (absDy > 0) {
            Rect vClearRect;

            vClearRect.left = clipRect.left;
            vClearRect.top = (dY < 0) ? clipRect.top : clipRect.bottom - absDy;
            vClearRect.right = clipRect.right;
            vClearRect.bottom = (dY < 0) ? clipRect.top + absDy : clipRect.bottom;
            Console_FillRect(self, vClearRect, ' ');
        }


        if (absDx > 0) {
            Rect hClearRect;

            hClearRect.left = (dX < 0) ? clipRect.left : clipRect.right - absDx;
            hClearRect.top = (dY < 0) ? clipRect.top + absDy : clipRect.top;
            hClearRect.right = (dX < 0) ? clipRect.left + absDx : clipRect.right;
            hClearRect.bottom = (dY < 0) ? clipRect.bottom : clipRect.bottom - absDy;

            Console_FillRect(self, hClearRect, ' ');
        }
    }
    else {
        Console_ClearScreen(self, kClearScreenMode_Whole);
    }
}

// Clears the console screen.
// \param self the console
// \param mode the clear screen mode
void Console_ClearScreen(ConsoleRef _Nonnull self, ClearScreenMode mode)
{
    switch (mode) {
        case kClearScreenMode_ToEnd:
            Console_FillRect(self, Rect_Make(self->x, self->y, self->bounds.right, self->y + 1), ' ');
            Console_FillRect(self, Rect_Make(0, self->y + 1, self->bounds.right, self->bounds.bottom), ' ');
            break;

        case kClearScreenMode_ToBeginning:
            // Includes the character at the cursor position
            Console_FillRect(self, Rect_Make(0, self->y, self->x + 1, self->y + 1), ' ');
            Console_FillRect(self, Rect_Make(0, 0, self->bounds.right, self->y), ' ');
            break;

        case kClearScreenMode_Whole:
        case kClearScreenMode_WholeAndScrollback:
            Console_FillRect(self, self->bounds, ' ');
            break;

        default:
            // Ignore
            break;
    }
}

// Clears the specified line. Does not change the cursor position.
void Console_ClearLine(ConsoleRef _Nonnull self, int y, ClearLineMode mode)
{
    if (Rect_Contains(self->bounds, 0, y)) {
        int left, right;

        switch (mode) {
            case kClearLineMode_ToEnd:
                left = self->x;
                right = self->bounds.right;
                break;

            case kClearLineMode_ToBeginning:
                // Includes the character at the cursor position
                left = 0;
                right = self->x + 1;
                break;

            case kClearLineMode_Whole:
                left = 0;
                right = self->bounds.right;
                break;

            default:
                // Ignore
                return;
        }

        Console_FillRect(self, Rect_Make(left, y, right, y + 1), ' ');
    }
}

void Console_SaveCursorState(ConsoleRef _Nonnull self)
{
    self->savedCursorState.gl = self->gl;
    self->savedCursorState.x = self->x;
    self->savedCursorState.y = self->y;
    self->savedCursorState.foregroundColor = self->foregroundColor;
    self->savedCursorState.backgroundColor = self->backgroundColor;
    self->savedCursorState.characterRendition = self->characterRendition;
}

void Console_RestoreCursorState(ConsoleRef _Nonnull self)
{
    self->gl = self->savedCursorState.gl;
    self->gl_ss23 = -1;
    self->characterRendition = self->savedCursorState.characterRendition;
    Console_SetForegroundColor(self, self->savedCursorState.foregroundColor);
    Console_SetBackgroundColor(self, self->savedCursorState.backgroundColor);
    Console_MoveCursorTo(self, self->savedCursorState.x, self->savedCursorState.y);
}

// Scrolling is expensive because the CPU has to copy the whole screen. So if we
// have to scroll up by a line, then we look ahead in the output that we haven't
// processed yet and we scroll by all the lines that it is going to need in one go.
//
// This function returns how many more times the output is going to scroll the
// screen up by a line, assuming that the cursor is in column 'x' of the bottom
// line. The caller scrolls by this many additional lines and places the cursor the
// same number of lines above the bottom line. The output then fills in the lines
// and the end result is the same as if we would have scrolled line by line.
//
// This only works if the output does nothing but print characters and advance to
// the next line. So we stop at the first byte that may do something else, like
// an escape sequence. We also stop at a non-ASCII character to keep this simple.
// At most 'maxCount' is returned.
static int Console_CountUpcomingScrolls(ConsoleRef _Nonnull self, int x, int maxCount)
{
    const int eX = self->bounds.right - 1;
    const unsigned char* p = self->ahead;
    int count = 0;

    // The upcoming bytes belong to an escape sequence if we're in the middle of one
    if (!vtparser_isground(&self->vtparser)) {
        return 0;
    }

    while (p < self->aheadEnd && count < maxCount) {
        const unsigned char ch = *p++;

        if (ch >= 0x20 && ch < 0x7f) {
            if (x < eX) {
                x++;
            }
            else if (self->flags.isAutoWrapEnabled) {
                x = 0;
                count++;
            }
        }
        else if (ch == '\n') {
            x = 0;
            count++;
        }
        else if (ch == '\r') {
            x = 0;
        }
        else if (ch == '\t') {
            x = __min(TabStops_GetNextStop(&self->hTabStops, x, Rect_GetWidth(self->bounds)), eX);
        }
        else {
            break;
        }
    }

    return count;
}

// Scrolls the screen up because the cursor has moved to line 'y', which is below
// the bottom line. 'x' is the new column of the cursor. Returns the new line of the
// cursor.
static int Console_ScrollUpToLine(ConsoleRef _Nonnull self, int x, int y)
{
    const int eY = self->bounds.bottom - 1;
    const int nExtraLines = Console_CountUpcomingScrolls(self, x, eY);

    Console_ScrollBy(self, 0, y - eY + nExtraLines);
    return eY - nExtraLines;
}

// Moves the console position by the given delta values.
// \param self the console
// \param mode how the cursor movement should be handled if it tries to go past the margins
// \param dx the X delta
// \param dy the Y delta
void Console_MoveCursor(ConsoleRef _Nonnull self, CursorMovement mode, int dx, int dy)
{
    if (dx == 0 && dy == 0) {
        return;
    }
    
    const int aX = 0;
    const int aY = 0;
    const int eX = self->bounds.right - 1;
    const int eY = self->bounds.bottom - 1;
    int x = self->x + dx;
    int y = self->y + dy;

    switch (mode) {
        case kCursorMovement_Clamp:
            x = __max(__min(x, eX), aX);
            y = __max(__min(y, eY), aY);
            break;

        case kCursorMovement_AutoWrap:
            if (x < aX) {
                x = aX;
            }
            else if (x > eX) {
                x = aX;
                y++;
            }

            if (y < aY) {
                Console_ScrollBy(self, 0, y);
                y = aY;
            }
            else if (y > eY) {
                y = Console_ScrollUpToLine(self, x, y);
            }
            break;

        case kCursorMovement_AutoScroll:
            x = __max(__min(x, eX), aX);

            if (y < aY) {
                Console_ScrollBy(self, 0, y);
                y = aY;
            }
            else if (y > eY) {
                y = Console_ScrollUpToLine(self, x, y);
            }

            break;

        default:
            abort();
            break;
    }

    self->x = x;
    self->y = y;
}

// Sets the console position. The next print() will start printing at this
// location.
// \param self the console
// \param x the X position
// \param y the Y position
void Console_MoveCursorTo(ConsoleRef _Nonnull self, int x, int y)
{
    Console_MoveCursor(self, kCursorMovement_Clamp, x - self->x, y - self->y);
}


// Sends a terminal report to the application. This never blocks. The terminal
// drops the report if the application doesn't read its input.
void Console_PostReport(ConsoleRef _Nonnull self, const char* _Nonnull msg)
{
    const size_t len = strlen(msg);

    if (len > 0) {
        (void)fd_write(self->term_fd, msg, len);
    }
}


////////////////////////////////////////////////////////////////////////////////
// Processing input bytes
////////////////////////////////////////////////////////////////////////////////

// Maps the given Unicode code point to a glyph and prints it. Code points
// U+0000 - U+007F go through the active character set (GL).
// \param self the console
// \param ch the code point
void Console_PrintChar(ConsoleRef _Nonnull self, uint32_t ch)
{
    // The cursor position is always valid and inside the framebuffer
    if (self->flags.isInsertionMode) {
        Console_CopyRect(self, Rect_Make(self->x, self->y, self->bounds.right - 1, self->y + 1), Point_Make(self->x + 1, self->y));
    }

    Console_DrawChar(self, ch, self->x, self->y);
    Console_MoveCursor(self, (self->flags.isAutoWrapEnabled) ? kCursorMovement_AutoWrap : kCursorMovement_Clamp, 1, 0);

    // A single shift (SS2, SS3) applies to the next printed character only
    if (self->gl_ss23 >= 0) {
        self->gl = self->gl_ss23;
        self->gl_ss23 = -1;
    }
}

void Console_Execute_BEL(ConsoleRef _Nonnull self)
{
    // XXX implement me
    // XXX flash screen?
}

void Console_Execute_HT(ConsoleRef _Nonnull self)
{
    Console_MoveCursorTo(self, TabStops_GetNextStop(&self->hTabStops, self->x, Rect_GetWidth(self->bounds)), self->y);
}

// Line feed may be IND or NEL depending on a setting (that doesn't exist yet)
void Console_Execute_LF(ConsoleRef _Nonnull self)
{
    Console_MoveCursor(self, kCursorMovement_AutoScroll, -self->x, 1);
}

void Console_Execute_BS(ConsoleRef _Nonnull self)
{
    if (self->x > 0) {
        // BS moves 1 cell to the left. It moves all characters in the line and
        // to the right of the cursor one column to the left if insertion mode
        // is enabled.
        if (self->flags.isInsertionMode) {
            Console_CopyRect(self, Rect_Make(self->x, self->y, self->bounds.right, self->y + 1), Point_Make(self->x - 1, self->y));
            Console_FillRect(self, Rect_Make(self->bounds.right - 1, self->y, self->bounds.right, self->y + 1), ' ');
        }
        Console_MoveCursor(self, kCursorMovement_Clamp, -1, 0);
    }
}

void Console_Execute_DEL(ConsoleRef _Nonnull self)
{
    // Destructive DEL (appropriate for replace mode)
#if 0
    if (self->x > 0) {
        Console_MoveCursor(self, kCursorMovement_Clamp, -1, 0);
        Console_DrawChar(self, ' ', self->x, self->y);
    }
#endif
    if (self->x < self->bounds.right - 1) {
        // DEL does not change the position.
        Console_CopyRect(self, Rect_Make(self->x + 1, self->y, self->bounds.right, self->y + 1), Point_Make(self->x, self->y));
        Console_FillRect(self, Rect_Make(self->bounds.right - 1, self->y, self->bounds.right, self->y + 1), ' ');
    }
}

// Deletes 'nChars' characters at the cursor position. The characters to the
// right of the deleted characters move left and blanks fill the end of the line.
void Console_Execute_DCH(ConsoleRef _Nonnull self, int nChars)
{
    nChars = __max(__min(nChars, self->bounds.right - self->x), 0);
    if (nChars == 0) {
        return;
    }

    Console_CopyRect(self, Rect_Make(self->x + nChars, self->y, self->bounds.right, self->y + 1), Point_Make(self->x, self->y));
    Console_FillRect(self, Rect_Make(self->bounds.right - nChars, self->y, self->bounds.right, self->y + 1), ' ');
}

// Inserts 'nLines' blank lines at the cursor line. The cursor line and the
// lines below it move down and lines that move past the bottom margin are
// lost. Moves the cursor to the first column.
void Console_Execute_IL(ConsoleRef _Nonnull self, int nLines)
{
    nLines = __max(__min(nLines, self->bounds.bottom - self->y), 0);

    if (nLines > 0) {
        Console_CopyRect(self, Rect_Make(0, self->y, self->bounds.right, self->bounds.bottom - nLines), Point_Make(0, self->y + nLines));
        Console_FillRect(self, Rect_Make(0, self->y, self->bounds.right, self->y + nLines), ' ');
    }
    Console_MoveCursorTo(self, 0, self->y);
}

// Deletes 'nLines' lines starting at the cursor line. The lines below them move
// up and blank lines are added at the bottom margin. Moves the cursor to the
// first column.
void Console_Execute_DL(ConsoleRef _Nonnull self, int nLines)
{
    nLines = __max(__min(nLines, self->bounds.bottom - self->y), 0);

    if (nLines > 0) {
        Console_CopyRect(self, Rect_Make(0, self->y + nLines, self->bounds.right, self->bounds.bottom), Point_Make(0, self->y));
        Console_FillRect(self, Rect_Make(0, self->bounds.bottom - nLines, self->bounds.right, self->bounds.bottom), ' ');
    }
    Console_MoveCursorTo(self, 0, self->y);
}

// Processes a decoded code point of the output stream. C0 controls and ASCII
// characters go through the escape sequence parser. All other code points are
// printed if the parser is in its ground state and are ignored inside of an
// escape sequence. The C1 controls U+0080 - U+009F are not supported and
// ignored.
static void Console_ProcessChar(ConsoleRef _Nonnull self, uint32_t ch)
{
    if (ch < 0x80) {
        vtparser_byte(&self->vtparser, (unsigned char)ch);
    }
    else if (ch >= 0xa0 && vtparser_isground(&self->vtparser)) {
        Console_PrintChar(self, ch);
    }
}

// Decodes the given UTF-8 byte sequence and processes the resulting code points.
// A character may span multiple writes. Invalid byte sequences are printed as
// the replacement character.
static void Console_WriteBytes(ConsoleRef _Nonnull self, const unsigned char* _Nonnull pChars, ssize_t nBytes)
{
    // Index based so that a buffer at the end of the address space can't make
    // an end pointer wrap around
    for (ssize_t i = 0; i < nBytes; i++) {
        const unsigned char by = pChars[i];

        // Fast path for ASCII
        if (by < 0x80 && __utf8_state_isinitial(&self->utf8)) {
            self->ahead = &pChars[i + 1];
            self->aheadEnd = &pChars[nBytes];
            vtparser_byte(&self->vtparser, by);
            continue;
        }

        // No look ahead because we may process 'by' twice
        self->ahead = self->aheadEnd;

        for (;;) {
            const bool wasPending = !__utf8_state_isinitial(&self->utf8);
            uint32_t ch;
            const int r = __utf8_decode(&self->utf8, (const char*)&by, 1, &ch);

            if (r > 0) {
                Console_ProcessChar(self, ch);
            }
            else if (r == __UTF8_INVALID) {
                Console_ProcessChar(self, UNICODE_REPLACEMENT_CHAR);

                // 'by' broke off an incomplete character. It may start a new
                // character (e.g. ESC), so decode it again from the initial
                // state
                if (wasPending) {
                    continue;
                }
            }
            break;
        }
    }

    // The buffer belongs to the caller
    self->ahead = NULL;
    self->aheadEnd = NULL;
}

void Console_Write(ConsoleRef _Nonnull self, const void* _Nonnull pBuffer, size_t nBytesToWrite)
{
    Console_WriteBytes(self, pBuffer, (ssize_t)nBytesToWrite);
    Console_UpdateCursorVisuals(self);
}

void Console_GetScreenSize(ConsoleRef _Nonnull self, tty_bounds_t* _Nonnull scr)
{
    scr->columns = self->bounds.right;
    scr->rows = self->bounds.bottom;
}
