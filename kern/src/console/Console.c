// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "Console.h"
#include <string.h>
#include <driver/hw/m68k-amiga/graphics/gdc.h>
#include <ext/math.h>

#define GLYPH_HEIGHT    8
#define TAB_WIDTH       8
#define TEXT_COLOR      2   /* Green */

// Glyphs for the characters 0x20 - 0x7f
extern const char glyphs_8x8_ascii[96][GLYPH_HEIGHT];


// Protected by the gdc lock
static gd_image_data_t  gPixels;
static int              gColumns;
static int              gRows;
static int              gX;         // == gColumns if the next character goes to the next line
static int              gY;
static unsigned int     gUseCount;  // Use count of the front buffer at the time of the last write


static void _clear_rows(int row, int count)
{
    const size_t rowSize = gPixels.bytesPerRow * GLYPH_HEIGHT;

    for (size_t p = 0; p < gPixels.planeCount; p++) {
        memset((char*)gPixels.plane[p] + row * rowSize, 0, count * rowSize);
    }
}

static void _new_line(void)
{
    gX = 0;

    if (gY < gRows - 1) {
        gY++;
    }
    else {
        const size_t rowSize = gPixels.bytesPerRow * GLYPH_HEIGHT;

        for (size_t p = 0; p < gPixels.planeCount; p++) {
            char* dp = gPixels.plane[p];

            memmove(dp, dp + rowSize, (gRows - 1) * rowSize);
        }
    }

    // A fatal error message is printed on top of whatever is on the screen
    _clear_rows(gY, 1);
}

static void _draw_char(char ch)
{
    const char* gp = glyphs_8x8_ascii[ch - 0x20];
    const int color = (gPixels.planeCount > 1) ? TEXT_COLOR : 1;

    for (size_t p = 0; p < gPixels.planeCount; p++) {
        const int mask = (color & (1 << p)) ? 0xff : 0;
        char* dp = (char*)gPixels.plane[p] + gY * GLYPH_HEIGHT * gPixels.bytesPerRow + gX;

        for (int i = 0; i < GLYPH_HEIGHT; i++) {
            *dp = gp[i] & mask;
            dp += gPixels.bytesPerRow;
        }
    }
}

static void _write(const char* _Nonnull buf, ssize_t nbytes)
{
    for (ssize_t i = 0; i < nbytes; i++) {
        unsigned char ch = buf[i];

        switch (ch) {
            case '\b':
                if (gX > 0) {
                    gX--;
                }
                break;

            case '\t':
                if (gX < gColumns) {
                    gX = __min((gX / TAB_WIDTH + 1) * TAB_WIDTH, gColumns - 1);
                }
                break;

            case '\n':
                _new_line();
                break;

            case '\r':
                gX = 0;
                break;

            default:
                // Ignore control characters and the continuation bytes of UTF-8
                // sequences. The latter gives us one '?' per character
                if (ch < 0x20 || (ch & 0xc0) == 0x80) {
                    break;
                }
                if (ch >= 0x7f) {
                    ch = '?';
                }

                if (gX == gColumns) {
                    _new_line();
                }
                _draw_char(ch);
                gX++;
                break;
        }
    }
}

// Gets access to the pixels of the front buffer. Returns false if there is no
// display or it belongs to a process and 'force' is false.
static bool _acquire_display(bool force, unsigned int* _Nonnull pUseCount)
{
    int width, height;

    if (!gdcGetFrontBuffer(force, &gPixels, &width, &height, pUseCount)) {
        return false;
    }

    gColumns = width >> 3;
    gRows = height / GLYPH_HEIGHT;
    return true;
}

void Console_Write(const char* _Nonnull buf, ssize_t nbytes)
{
    unsigned int useCount;

    gdcLock();
    if (_acquire_display(false, &useCount)) {
        if (gUseCount != useCount) {
            gUseCount = useCount;
            gX = 0;
            gY = 0;
            _clear_rows(0, gRows);
        }

        _write(buf, nbytes);
    }
    gdcUnlock();
}

bool Console_BeginPanic(void)
{
    unsigned int useCount;

    if (!_acquire_display(true, &useCount)) {
        return false;
    }

    gX = 0;
    gY = 0;
    _clear_rows(0, 1);
    return true;
}

void Console_PanicWrite(const char* _Nonnull buf, ssize_t nbytes)
{
    _write(buf, nbytes);
}
