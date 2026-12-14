//
//  fwide.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <wchar.h>
#include <ext/__utf8.h>


// C99 7.24.3.5: 'mode' > 0 tries to make the stream wide oriented and 'mode'
// < 0 byte oriented. The orientation of a stream can only be set once. Returns
// > 0 if the stream is wide oriented, < 0 if it is byte oriented and 0 if it
// has no orientation yet.
int fwide(FILE * _Nonnull s, int mode)
{
    int r;

    __flock(s);
    if (s->flags.orientation == __kStreamOrientation_Unknown) {
        if (mode > 0) {
            s->flags.orientation = __kStreamOrientation_Wide;
        }
        else if (mode < 0) {
            s->flags.orientation = __kStreamOrientation_Byte;
        }
    }

    switch (s->flags.orientation) {
        case __kStreamOrientation_Wide: r = 1; break;
        case __kStreamOrientation_Byte: r = -1; break;
        default:                        r = 0; break;
    }
    __funlock(s);

    return r;
}
