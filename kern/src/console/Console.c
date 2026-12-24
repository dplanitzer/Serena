// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021 Dietmar Planitzer
//

#include "ConsolePriv.h"
#include <assert.h>
#include <string.h>
#include <driver/hid/IOHIDManager.h>
#include <driver/IODriver.h>
#include <driver/IORegistry.h>
#include <ext/nanotime.h>
#include <kern/kernlib.h>
#include <kpi/fd.h>
#include <kpi/file.h>
#include <kpi/fs_perms.h>
#include <kpi/hid.h>

ConsoleRef gConsole;
IOCATS_DEF(g_fb_cats, IOVID_FB);


// Creates a new console object. The console displays its output on the best
// matching framebuffer driver and reads its input from the HID manager.
// \param pOutSelf receives the console; NULL on failure
// \return EOK or an error code
errno_t Console_Create(ConsoleRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    kdispatch_attr_t attr = KDISPATCH_ATTR_INIT_SERIAL_URGENT(KDISPATCH_PRI_NORMAL, "con");
    ConsoleRef self;

    try(Object_Create(class(Console), 0, (void**)&self));
    
    mtx_init(&self->mtx);
    cnd_init(&self->readerCnd);

    try(kdispatch_create(&attr, &self->dq));

    // Connect to the HID manager
    self->hid = gIOHIDManager;
    try(cbuf_init(&self->reportsQueue, 4 * (MAX_MESSAGE_LENGTH + 1)));

    // Open the framebuffer
    try(IORegistry_OpenBestMatch(gIORegistry, g_fb_cats, O_RDWR, (IODriverRef*)&self->drv));
    self->chb.count = 0;
    self->keyMap = (const KeyMap*) gKeyMap_usa;
    self->compatibilityMode = kCompatibilityMode_ANSI;


    // Initialize the ANSI escape sequence parser
    vtparser_init(&self->vtparser, (vt52parse_callback_t)Console_VT52_ParseByte_Locked, (vt500parse_callback_t)Console_VT100_ParseByte_Locked, self);


    // Initialize the video subsystem
    try(Console_InitVideo(self));


    // Reset the console to the default configuration
    try(Console_ResetState_Locked(self));


    *pOutSelf = self;
    return EOK;
    
catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

// Deallocates the console.
// \param self the console
// Note that this may be called on a partially initialized console if
// Console_Create() fails.
void Console_deinit(ConsoleRef _Nonnull self)
{
    // Cancels the text cursor timer, hides the text cursor and releases the
    // graphics resources. Needs the dispatch queue to still exist
    Console_DeinitVideo(self);

    if (self->dq) {
        kdispatch_terminate(self->dq, KDISPATCH_TERMINATE_AWAIT_ALL);
        kdispatch_destroy(self->dq);
        self->dq = NULL;
    }

    cbuf_deinit(&self->reportsQueue);

    self->keyMap = NULL;
    TabStops_Deinit(&self->hTabStops);
        
    cnd_deinit(&self->readerCnd);
    mtx_deinit(&self->mtx);

    if (self->drv) {
        IODriver_Close(self->drv);
        Object_Release(self->drv);
        self->drv = NULL;
    }

    self->hid = NULL;
}

void Console_Start(ConsoleRef _Nonnull self)
{
    mtx_lock(&self->mtx);

    // Clear the console screen
    Console_ClearScreen_Locked(self, kClearScreenMode_WholeAndScrollback);


    // Start cursor blinking
    Console_UpdateCursorVisuals_Locked(self);

    mtx_unlock(&self->mtx);
}

errno_t Console_ResetState_Locked(ConsoleRef _Nonnull self)
{
    decl_try_err();

    self->gl = kCharacterSet_G0;
    self->gl_ss23 = -1;
    self->g[kCharacterSet_G0] = &kFont_VT100_US;
    self->g[kCharacterSet_G1] = &kFont_VT100_UK;
    self->g[kCharacterSet_G2] = &kFont_VT100_UK;
    self->g[kCharacterSet_G3] = &kFont_VT100_LDCS;

    self->lineHeight = Font_GetFontHeight(self->g[kCharacterSet_G0]);
    self->characterWidth = Font_GetFontWidth(self->g[kCharacterSet_G0]);

    self->bounds = Rect_Make(0, 0, self->pixelsWidth / self->characterWidth, self->pixelsHeight / self->lineHeight);

    Console_ResetCharacterAttributes_Locked(self);
    Console_MoveCursorTo_Locked(self, 0, 0);

    // The saved cursor state must always be valid, since a restore (DECRC)
    // may come before any save (DECSC)
    Console_SaveCursorState_Locked(self);

    // Keep the old tab stops if we can't allocate the new ones
    TabStops newTabStops;
    try(TabStops_Init(&newTabStops, __max(Rect_GetWidth(self->bounds) / 8, 0), 8));
    TabStops_Deinit(&self->hTabStops);
    self->hTabStops = newTabStops;

    self->flags.isTextCursorBlinkerEnabled = true;
    self->flags.isTextCursorVisible = true;
    self->flags.isAutoWrapEnabled = true;
    self->flags.isInsertionMode = false;
    
    return EOK;

catch:
    return err;
}

void Console_ResetCharacterAttributes_Locked(ConsoleRef _Nonnull self)
{
    Console_SetDefaultForegroundColor_Locked(self);
    Console_SetDefaultBackgroundColor_Locked(self);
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
void Console_SetCompatibilityMode_Locked(ConsoleRef _Nonnull self, CompatibilityMode mode)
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
static void Console_ScrollBy_Locked(ConsoleRef _Nonnull self, int dX, int dY)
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

            Console_CopyRect_Locked(self, copyRect, dstLoc);
        }


        if (absDy > 0) {
            Rect vClearRect;

            vClearRect.left = clipRect.left;
            vClearRect.top = (dY < 0) ? clipRect.top : clipRect.bottom - absDy;
            vClearRect.right = clipRect.right;
            vClearRect.bottom = (dY < 0) ? clipRect.top + absDy : clipRect.bottom;
            Console_FillRect_Locked(self, vClearRect, ' ');
        }


        if (absDx > 0) {
            Rect hClearRect;

            hClearRect.left = (dX < 0) ? clipRect.left : clipRect.right - absDx;
            hClearRect.top = (dY < 0) ? clipRect.top + absDy : clipRect.top;
            hClearRect.right = (dX < 0) ? clipRect.left + absDx : clipRect.right;
            hClearRect.bottom = (dY < 0) ? clipRect.bottom : clipRect.bottom - absDy;

            Console_FillRect_Locked(self, hClearRect, ' ');
        }
    }
    else {
        Console_ClearScreen_Locked(self, kClearScreenMode_Whole);
    }
}

// Clears the console screen.
// \param self the console
// \param mode the clear screen mode
void Console_ClearScreen_Locked(ConsoleRef _Nonnull self, ClearScreenMode mode)
{
    switch (mode) {
        case kClearScreenMode_ToEnd:
            Console_FillRect_Locked(self, Rect_Make(self->x, self->y, self->bounds.right, self->y + 1), ' ');
            Console_FillRect_Locked(self, Rect_Make(0, self->y + 1, self->bounds.right, self->bounds.bottom), ' ');
            break;

        case kClearScreenMode_ToBeginning:
            // Includes the character at the cursor position
            Console_FillRect_Locked(self, Rect_Make(0, self->y, self->x + 1, self->y + 1), ' ');
            Console_FillRect_Locked(self, Rect_Make(0, 0, self->bounds.right, self->y), ' ');
            break;

        case kClearScreenMode_Whole:
        case kClearScreenMode_WholeAndScrollback:
            Console_FillRect_Locked(self, self->bounds, ' ');
            break;

        default:
            // Ignore
            break;
    }
}

// Clears the specified line. Does not change the cursor position.
void Console_ClearLine_Locked(ConsoleRef _Nonnull self, int y, ClearLineMode mode)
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

        Console_FillRect_Locked(self, Rect_Make(left, y, right, y + 1), ' ');
    }
}

void Console_SaveCursorState_Locked(ConsoleRef _Nonnull self)
{
    self->savedCursorState.gl = self->gl;
    self->savedCursorState.x = self->x;
    self->savedCursorState.y = self->y;
    self->savedCursorState.foregroundColor = self->foregroundColor;
    self->savedCursorState.backgroundColor = self->backgroundColor;
    self->savedCursorState.characterRendition = self->characterRendition;
}

void Console_RestoreCursorState_Locked(ConsoleRef _Nonnull self)
{
    self->gl = self->savedCursorState.gl;
    self->gl_ss23 = -1;
    self->characterRendition = self->savedCursorState.characterRendition;
    Console_SetForegroundColor_Locked(self, self->savedCursorState.foregroundColor);
    Console_SetBackgroundColor_Locked(self, self->savedCursorState.backgroundColor);
    Console_MoveCursorTo_Locked(self, self->savedCursorState.x, self->savedCursorState.y);
}

// Moves the console position by the given delta values.
// \param self the console
// \param mode how the cursor movement should be handled if it tries to go past the margins
// \param dx the X delta
// \param dy the Y delta
void Console_MoveCursor_Locked(ConsoleRef _Nonnull self, CursorMovement mode, int dx, int dy)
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
                Console_ScrollBy_Locked(self, 0, y);
                y = aY;
            }
            else if (y > eY) {
                Console_ScrollBy_Locked(self, 0, y - eY);
                y = eY;
            }
            break;

        case kCursorMovement_AutoScroll:
            x = __max(__min(x, eX), aX);

            if (y < aY) {
                Console_ScrollBy_Locked(self, 0, y);
                y = aY;
            }
            else if (y > eY) {
                Console_ScrollBy_Locked(self, 0, y - eY);
                y = eY;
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
void Console_MoveCursorTo_Locked(ConsoleRef _Nonnull self, int x, int y)
{
    Console_MoveCursor_Locked(self, kCursorMovement_Clamp, x - self->x, y - self->y);
}


////////////////////////////////////////////////////////////////////////////////
// Terminal reports queue
////////////////////////////////////////////////////////////////////////////////

// Posts a terminal report to the reports queue. The message length may not
// exceed MAX_MESSAGE_LENGTH.
void Console_PostReport_Locked(ConsoleRef _Nonnull self, const char* msg)
{
    const ssize_t nBytesToWrite = strlen(msg) + 1;
    assert(nBytesToWrite < (MAX_MESSAGE_LENGTH + 1));

    // Make space for the new message by removing the oldest (full) message(s)
    while (cbuf_writable(&self->reportsQueue) < nBytesToWrite) {
        char b;

        // Remove a full message
        do {
            cbuf_get(&self->reportsQueue, &b);
        } while (b != 0);
    }

    // Queue the new terminal report (including the trailing \0)
    cbuf_puts(&self->reportsQueue, msg, nBytesToWrite);
}


////////////////////////////////////////////////////////////////////////////////
// Processing input bytes
////////////////////////////////////////////////////////////////////////////////

// Maps the given Unicode code point to a glyph and prints it. Code points
// U+0000 - U+007F go through the active character set (GL).
// \param self the console
// \param ch the code point
void Console_PrintChar_Locked(ConsoleRef _Nonnull self, uint32_t ch)
{
    // The cursor position is always valid and inside the framebuffer
    if (self->flags.isInsertionMode) {
        Console_CopyRect_Locked(self, Rect_Make(self->x, self->y, self->bounds.right - 1, self->y + 1), Point_Make(self->x + 1, self->y));
    }

    Console_DrawChar_Locked(self, ch, self->x, self->y);
    Console_MoveCursor_Locked(self, (self->flags.isAutoWrapEnabled) ? kCursorMovement_AutoWrap : kCursorMovement_Clamp, 1, 0);

    // A single shift (SS2, SS3) applies to the next printed character only
    if (self->gl_ss23 >= 0) {
        self->gl = self->gl_ss23;
        self->gl_ss23 = -1;
    }
}

void Console_Execute_BEL_Locked(ConsoleRef _Nonnull self)
{
    // XXX implement me
    // XXX flash screen?
}

void Console_Execute_HT_Locked(ConsoleRef _Nonnull self)
{
    Console_MoveCursorTo_Locked(self, TabStops_GetNextStop(&self->hTabStops, self->x, Rect_GetWidth(self->bounds)), self->y);
}

// Line feed may be IND or NEL depending on a setting (that doesn't exist yet)
void Console_Execute_LF_Locked(ConsoleRef _Nonnull self)
{
    Console_MoveCursor_Locked(self, kCursorMovement_AutoScroll, -self->x, 1);
}

void Console_Execute_BS_Locked(ConsoleRef _Nonnull self)
{
    if (self->x > 0) {
        // BS moves 1 cell to the left. It moves all characters in the line and
        // to the right of the cursor one column to the left if insertion mode
        // is enabled.
        if (self->flags.isInsertionMode) {
            Console_CopyRect_Locked(self, Rect_Make(self->x, self->y, self->bounds.right, self->y + 1), Point_Make(self->x - 1, self->y));
            Console_FillRect_Locked(self, Rect_Make(self->bounds.right - 1, self->y, self->bounds.right, self->y + 1), ' ');
        }
        Console_MoveCursor_Locked(self, kCursorMovement_Clamp, -1, 0);
    }
}

void Console_Execute_DEL_Locked(ConsoleRef _Nonnull self)
{
    // Destructive DEL (appropriate for replace mode)
#if 0
    if (self->x > 0) {
        Console_MoveCursor_Locked(self, kCursorMovement_Clamp, -1, 0);
        Console_DrawChar_Locked(self, ' ', self->x, self->y);
    }
#endif
    if (self->x < self->bounds.right - 1) {
        // DEL does not change the position.
        Console_CopyRect_Locked(self, Rect_Make(self->x + 1, self->y, self->bounds.right, self->y + 1), Point_Make(self->x, self->y));
        Console_FillRect_Locked(self, Rect_Make(self->bounds.right - 1, self->y, self->bounds.right, self->y + 1), ' ');
    }
}

// Deletes 'nChars' characters at the cursor position. The characters to the
// right of the deleted characters move left and blanks fill the end of the line.
void Console_Execute_DCH_Locked(ConsoleRef _Nonnull self, int nChars)
{
    nChars = __max(__min(nChars, self->bounds.right - self->x), 0);
    if (nChars == 0) {
        return;
    }

    Console_CopyRect_Locked(self, Rect_Make(self->x + nChars, self->y, self->bounds.right, self->y + 1), Point_Make(self->x, self->y));
    Console_FillRect_Locked(self, Rect_Make(self->bounds.right - nChars, self->y, self->bounds.right, self->y + 1), ' ');
}

// Inserts 'nLines' blank lines at the cursor line. The cursor line and the
// lines below it move down and lines that move past the bottom margin are
// lost. Moves the cursor to the first column.
void Console_Execute_IL_Locked(ConsoleRef _Nonnull self, int nLines)
{
    nLines = __max(__min(nLines, self->bounds.bottom - self->y), 0);

    if (nLines > 0) {
        Console_CopyRect_Locked(self, Rect_Make(0, self->y, self->bounds.right, self->bounds.bottom - nLines), Point_Make(0, self->y + nLines));
        Console_FillRect_Locked(self, Rect_Make(0, self->y, self->bounds.right, self->y + nLines), ' ');
    }
    Console_MoveCursorTo_Locked(self, 0, self->y);
}

// Deletes 'nLines' lines starting at the cursor line. The lines below them move
// up and blank lines are added at the bottom margin. Moves the cursor to the
// first column.
void Console_Execute_DL_Locked(ConsoleRef _Nonnull self, int nLines)
{
    nLines = __max(__min(nLines, self->bounds.bottom - self->y), 0);

    if (nLines > 0) {
        Console_CopyRect_Locked(self, Rect_Make(0, self->y + nLines, self->bounds.right, self->bounds.bottom), Point_Make(0, self->y));
        Console_FillRect_Locked(self, Rect_Make(0, self->bounds.bottom - nLines, self->bounds.right, self->bounds.bottom), ' ');
    }
    Console_MoveCursorTo_Locked(self, 0, self->y);
}

static void Console_ReadReports_NonBlocking_Locked(ConsoleRef _Nonnull self, char* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    ssize_t nBytesRead = 0;

    while (nBytesRead < nBytesToRead) {
        bool done = false;

        while (true) {
            char b;

            if (cbuf_get(&self->reportsQueue, &b) == 0) {
                done = true;
                break;
            }
            if (b == 0) {
                break;
            }

            self->chb.buffer[self->chb.count++] = b;
        }
        if (done) {
            break;
        }

        int i = 0;
        while (nBytesRead < nBytesToRead && self->chb.count > 0) {
            pBuffer[nBytesRead++] = self->chb.buffer[i++];
            self->chb.count--;
        }

        if (self->chb.count > 0) {
            // We ran out of space in the buffer that the user gave us. Remember
            // which bytes we need to copy next time read() is called.
            self->chb.index = i;
            break;
        }
    }
    
    *nOutBytesRead = nBytesRead;
}

static errno_t Console_ReadEvents_Locked(ConsoleRef _Nonnull self, fd_flags_t flags, char* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    hid_event_t evt;
    ssize_t nBytesRead = 0;
    const bool isNonBlocking = (flags & O_NONBLOCK) == O_NONBLOCK;
    const nanotime_t* timp = (isNonBlocking) ? &NANOTIME_ZERO : &NANOTIME_INF;

    while (nBytesRead < nBytesToRead) {
        // Drop the console lock while getting an event since the get events call
        // may block and holding the lock while being blocked for a potentially
        // long time would prevent any other process from working with the
        // console
        mtx_unlock(&self->mtx);
        // XXX Need an API that allows me to read as many events as possible without blocking and that only blocks if there are no events available
        // XXX Or, probably, that's how the event driver read() should work in general
        errno_t e1 = IOHIDManager_GetNextEvent(self->hid, NULL, (nBytesRead == 0) ? timp : &NANOTIME_ZERO, &evt);
        mtx_lock(&self->mtx);
        // Other readers can not touch 'chb' while we didn't hold the lock since
        // reads are serialized (see Console_Read()). Writers don't use 'chb'
        if (e1 != EOK) {
            err = (nBytesRead == 0) ? e1 : EOK;
            break;
        }

        if (evt.type != HID_EVENT_KEY_DOWN) {
            continue;
        }


        self->chb.count = KeyMap_Map(self->keyMap, &evt.data.key, self->chb.buffer, MAX_MESSAGE_LENGTH);

        int i = 0;
        while (nBytesRead < nBytesToRead && self->chb.count > 0) {
            pBuffer[nBytesRead++] = self->chb.buffer[i++];
            self->chb.count--;
        }

        if (self->chb.count > 0) {
            // We ran out of space in the buffer that the user gave us. Remember
            // which bytes we need to copy next time read() is called.
            self->chb.index = i;
            break;
        }
    }
    
    *nOutBytesRead = nBytesRead;
    return err;
}

// Note that this read implementation will only block if there is no buffered
// data, no terminal reports and no events are available. It tries to do a
// non-blocking read as hard as possible even if it can't fully fill the user
// provided buffer.
// Reads are serialized: a read drops the console lock while it waits for input
// events and a second reader would otherwise overwrite the partial key byte
// sequence in 'chb' that the first reader left behind.
errno_t Console_Read(ConsoleRef _Nonnull self, fd_flags_t flags, void* _Nonnull pBuffer, ssize_t nBytesToRead, ssize_t* _Nonnull nOutBytesRead)
{
    decl_try_err();
    char* pChars = pBuffer;
    ssize_t nBytesRead = 0;
    ssize_t nTmpBytesRead;

    mtx_lock(&self->mtx);

    // Wait until no other read is in progress
    while (self->flags.isReaderActive) {
        if ((flags & O_NONBLOCK) == O_NONBLOCK) {
            mtx_unlock(&self->mtx);
            return EAGAIN;
        }

        if ((err = cnd_wait_abortable(&self->readerCnd, &self->mtx)) != EOK) {
            mtx_unlock(&self->mtx);
            return err;
        }
    }
    self->flags.isReaderActive = true;

    // First check whether we got a partial key byte sequence sitting in our key
    // mapping buffer and copy that one out.
    while (nBytesRead < nBytesToRead && self->chb.count > 0) {
        pChars[nBytesRead++] = self->chb.buffer[self->chb.index++];
        self->chb.count--;
    }


    if (!cbuf_empty(&self->reportsQueue)) {
        // Now check whether there are terminal reports pending. Those take
        // priority over input device events.
        Console_ReadReports_NonBlocking_Locked(self, &pChars[nBytesRead], nBytesToRead - nBytesRead, &nTmpBytesRead);
        nBytesRead += nTmpBytesRead;
    }


    if (nBytesRead == 0 && err == EOK) {
        // We haven't read any data so far. Read input events and block if none
        // are available either.
        const errno_t e1 = Console_ReadEvents_Locked(self, flags, &pChars[nBytesRead], nBytesToRead - nBytesRead, &nTmpBytesRead);
        if (e1 == EOK) {
            nBytesRead += nTmpBytesRead;
        } else {
            err = (nBytesRead == 0) ? e1 : EOK;
        }
    }

    self->flags.isReaderActive = false;
    // Broadcast: a single woken waiter could be aborted and leave the others waiting
    cnd_broadcast(&self->readerCnd);
    mtx_unlock(&self->mtx);

    *nOutBytesRead = nBytesRead;
    return err;
}

// Processes a decoded code point of the output stream. C0 controls and ASCII
// characters go through the escape sequence parser. All other code points are
// printed if the parser is in its ground state and are ignored inside of an
// escape sequence. The C1 controls U+0080 - U+009F are not supported and
// ignored.
static void Console_ProcessChar_Locked(ConsoleRef _Nonnull self, uint32_t ch)
{
    if (ch < 0x80) {
        vtparser_byte(&self->vtparser, (unsigned char)ch);
    }
    else if (ch >= 0xa0 && vtparser_isground(&self->vtparser)) {
        Console_PrintChar_Locked(self, ch);
    }
}

// Decodes the given UTF-8 byte sequence and processes the resulting code points.
// A character may span multiple writes. Invalid byte sequences are printed as
// the replacement character.
static void Console_WriteBytes_Locked(ConsoleRef _Nonnull self, const unsigned char* _Nonnull pChars, ssize_t nBytes)
{
    // Index based so that a buffer at the end of the address space can't make
    // an end pointer wrap around
    for (ssize_t i = 0; i < nBytes; i++) {
        const unsigned char by = pChars[i];

        // Fast path for ASCII
        if (by < 0x80 && __utf8_state_isinitial(&self->utf8)) {
            vtparser_byte(&self->vtparser, by);
            continue;
        }

        for (;;) {
            const bool wasPending = !__utf8_state_isinitial(&self->utf8);
            uint32_t ch;
            const int r = __utf8_decode(&self->utf8, (const char*)&by, 1, &ch);

            if (r > 0) {
                Console_ProcessChar_Locked(self, ch);
            }
            else if (r == __UTF8_INVALID) {
                Console_ProcessChar_Locked(self, UNICODE_REPLACEMENT_CHAR);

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
}

errno_t Console_TakeDisplay(ConsoleRef _Nonnull self)
{
    decl_try_err();

    mtx_lock(&self->mtx);
    switch (self->displayState) {
        case kDisplayState_Active:
            Console_ReleaseDisplay_Locked(self);
            self->displayState = kDisplayState_Taken;
            break;

        case kDisplayState_Returned:
            self->displayState = kDisplayState_Taken;
            break;

        default:
            err = EBUSY;
            break;
    }
    mtx_unlock(&self->mtx);

    return err;
}

void Console_ReturnDisplay(ConsoleRef _Nonnull self)
{
    // Don't acquire the display here. A process that gets terminated may still
    // have the framebuffer mapped at this point
    mtx_lock(&self->mtx);
    self->displayState = kDisplayState_Returned;
    mtx_unlock(&self->mtx);
}

// Acquires the display again after it was returned and starts out with an empty
// screen since we don't know what was on it. Tried again on the next write if
// this fails.
static void Console_ReclaimDisplay_Locked(ConsoleRef _Nonnull self)
{
    if (Console_AcquireDisplay_Locked(self) == EOK) {
        self->displayState = kDisplayState_Active;

        Console_SetCompatibilityMode_Locked(self, kCompatibilityMode_ANSI);
        __utf8_state_init(&self->utf8);
        // Only fails if there's no memory for new tab stops
        (void)Console_ResetState_Locked(self);
        Console_ClearScreen_Locked(self, kClearScreenMode_WholeAndScrollback);
    }
}

// Writes the given UTF-8 encoded byte sequence of characters to the console.
// The output is discarded while someone else uses the display.
// \param self the console
// \param pBuffer the byte sequence
// \param nBytesToWrite the number of bytes to write
// \param nOutBytesWritten receives the number of bytes written
// \return EOK
errno_t Console_Write(ConsoleRef _Nonnull self, fd_flags_t flags, const void* _Nonnull pBuffer, ssize_t nBytesToWrite, ssize_t* _Nonnull nOutBytesWritten)
{
    mtx_lock(&self->mtx);
    
    if (self->displayState == kDisplayState_Returned) {
        Console_ReclaimDisplay_Locked(self);
    }
    if (self->displayState == kDisplayState_Active) {
        Console_WriteBytes_Locked(self, pBuffer, nBytesToWrite);
        Console_UpdateCursorVisuals_Locked(self);
    }
    *nOutBytesWritten = nBytesToWrite;
    
    mtx_unlock(&self->mtx);

    return EOK;
}

void Console_WriteUnlocked(ConsoleRef _Nonnull self, const void* _Nonnull pBuffer, ssize_t nBytesToWrite)
{
    Console_WriteBytes_Locked(self, pBuffer, nBytesToWrite);
}

void Console_GetScreenSize(ConsoleRef _Nonnull self, con_screen_t* _Nonnull scr)
{
    mtx_lock(&self->mtx);
    scr->columns = self->bounds.right;
    scr->rows = self->bounds.bottom;
    mtx_unlock(&self->mtx);
}

void Console_GetCursorPosition(ConsoleRef _Nonnull self, con_cursor_t* _Nonnull crsr)
{
    mtx_lock(&self->mtx);
    crsr->x = self->x + 1;
    crsr->y = self->y + 1;
    mtx_unlock(&self->mtx);
}


class_func_defs(Console, Object,
override_func_def(deinit, Console, Object)
);
