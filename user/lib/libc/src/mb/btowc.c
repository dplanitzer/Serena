//
//  btowc.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <stdio.h>


// C99 7.24.6.1.1: only the bytes 0x00 - 0x7f are complete UTF-8 characters
wint_t btowc(int c)
{
    if (c == EOF || (unsigned char)c != c || c >= 0x80) {
        return WEOF;
    }
    return (wint_t)c;
}

// C99 7.24.6.1.2: only the code points U+0000 - U+007f are a single UTF-8 byte
int wctob(wint_t c)
{
    return (c >= 0 && c < 0x80) ? (int)c : EOF;
}
