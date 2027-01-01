// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "IOHIDDisplay.h"
#include <string.h>

//
// Screens
//

void IOHIDDisplay_getScreenResolution(IOHIDDisplayRef _Nonnull self, int16_t* _Nonnull pOutWidth, int16_t* _Nonnull pOutHeight)
{
    *pOutWidth = 0;
    *pOutHeight = 0;
}

void IOHIDDisplay_setChangeSignal(IOHIDDisplayRef _Nonnull self, vcpu_t _Nullable vp, int signo)
{
}


//
// Mouse Cursor
//

void IOHIDDisplay_getCursorConstraints(IOHIDDisplayRef _Nonnull self, IOHIDCursorConstraints* _Nonnull constraints)
{
    memset(constraints, 0, sizeof(IOHIDCursorConstraints));
}

errno_t IOHIDDisplay_setCursor(IOHIDDisplayRef _Nonnull self, const IOHIDCursor* _Nullable cursor)
{
    return EINVAL;
}

void IOHIDDisplay_updateCursor(IOHIDDisplayRef _Nonnull self, int16_t x, int16_t y, unsigned int flags)
{
}

bool IOHIDDisplay_isCursorShieldingRequired(IOHIDDisplayRef _Nonnull self)
{
    return false;
}

void IOHIDDisplay_shieldCursor(IOHIDDisplayRef _Nonnull self, int x, int y, int width, int height)
{
}


class_func_defs(IOHIDDisplay, IODriver,
func_def(getScreenResolution, IOHIDDisplay)
func_def(setChangeSignal, IOHIDDisplay)
func_def(getCursorConstraints, IOHIDDisplay)
func_def(setCursor, IOHIDDisplay)
func_def(updateCursor, IOHIDDisplay)
func_def(isCursorShieldingRequired, IOHIDDisplay)
func_def(shieldCursor, IOHIDDisplay)
);
