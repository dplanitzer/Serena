//
//  mbstowcs.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__mb.h"
#include <stdlib.h>


// C99 7.20.8.1: like mbsrtowcs() with a local initial state. At most 'n' wide
// characters are stored. A NULL 'pwcs' counts the wide characters (POSIX).
// Returns the number of wide characters without the terminating null wide
// character or (size_t)-1 with errno set to EILSEQ.
size_t mbstowcs(wchar_t * _Nullable _Restrict pwcs, const char * _Nonnull _Restrict s, size_t n)
{
    mbstate_t st = {0};
    const char* p = s;

    return mbsrtowcs(pwcs, &p, n, &st);
}

// C99 7.20.8.2: like wcsrtombs() with a local initial state. At most 'n' bytes
// are stored. A NULL 's' counts the bytes (POSIX). Returns the number of bytes
// without the terminating NUL or (size_t)-1 with errno set to EILSEQ.
size_t wcstombs(char * _Nullable _Restrict s, const wchar_t * _Nonnull _Restrict pwcs, size_t n)
{
    mbstate_t st = {0};
    const wchar_t* p = pwcs;

    return wcsrtombs(s, &p, n, &st);
}
