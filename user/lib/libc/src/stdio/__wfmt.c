//
//  __wfmt.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>


// Converts the wide format string 'wfmt' of the wprintf/wscanf functions to
// UTF-8. The formatter and scanner work on UTF-8 format strings. The result is
// stored in 'buf' if it fits and in a malloc()'d block otherwise. Returns NULL
// with errno set to EILSEQ or ENOMEM on failure. Free the result with
// __wfmt_free().
char * _Nullable __wfmt_to_mb(const wchar_t * _Nonnull wfmt, char * _Nonnull buf, size_t bufsize)
{
    mbstate_t st;
    const wchar_t* p = wfmt;

    memset(&st, 0, sizeof(st));
    const size_t len = wcsrtombs(NULL, &p, 0, &st);
    if (len == (size_t)-1) {
        return NULL;
    }

    char* r = (len < bufsize) ? buf : malloc(len + 1);
    if (r) {
        p = wfmt;
        memset(&st, 0, sizeof(st));
        (void) wcsrtombs(r, &p, len + 1, &st);
    }
    return r;
}

void __wfmt_free(char * _Nullable mbfmt, char * _Nonnull buf)
{
    if (mbfmt != buf) {
        free(mbfmt);
    }
}
