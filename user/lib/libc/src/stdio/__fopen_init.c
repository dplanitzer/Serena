// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "__stdio.h"
#include <stdlib.h>
#include <string.h>


int __fopen_init(FILE* _Nonnull _Restrict self, void* _Nullable context, const FILE_Callbacks* _Nonnull _Restrict callbacks, __FILE_Mode sm)
{
    if (callbacks == NULL) {
        errno = EINVAL;
        return EOF;
    }

    if ((sm & __kStreamMode_Read) != 0 && callbacks->read == NULL) {
        errno = EINVAL;
        return EOF;
    }
    if ((sm & __kStreamMode_Write) != 0 && callbacks->write == NULL) {
        errno = EINVAL;
        return EOF;
    }

    if ((sm & __kStreamMode_Reinit) == 0) {
        // Init

        memset(self, 0, sizeof(FILE));

        if ((sm & __kStreamMode_NoLocking) == 0) {
            const int err = mtx_init(&self->lock, mtx_plain);

            if (err != 0) {
                errno = err;
                return EOF;
            }
        }

        self->cb = *callbacks;
        self->context = context;
        self->mbstate = (__mbstate_t){0};
        self->flags.mode = sm & (__kStreamMode_Read | __kStreamMode_Write | __kStreamMode_Append);
        self->flags.bufferMode = _IONBF;
        self->flags.direction = __kStreamDirection_Unknown;
        self->flags.orientation = __kStreamOrientation_Unknown;
        self->flags.shouldFreeOnClose = ((sm & __kStreamMode_FreeOnClose) != 0) ? 1 : 0;
        self->flags.isUnlocked = ((sm & __kStreamMode_NoLocking) != 0) ? 1 : 0;
    }
    else {
        // Reinit. The caller holds the lock of the stream. That's why the locking
        // mode ('u') stays the way it is

        __fdiscard_buf(self);
        __fdiscard_ugb(self);

        self->cb = *callbacks;
        self->context = context;
        self->mbstate = (__mbstate_t){0};
        self->flags.mode = sm & (__kStreamMode_Read | __kStreamMode_Write | __kStreamMode_Append);
        self->flags.direction = __kStreamDirection_Unknown;
        self->flags.orientation = __kStreamOrientation_Unknown;
        self->flags.hasError = 0;   // C99 7.19.5.4: freopen() clears the error
        self->flags.hasEof = 0;     // and end-of-file indicators
    }

    return 0;
}
