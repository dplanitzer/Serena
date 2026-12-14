//
//  __wcs_numstr.c
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "__wcs.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>


// True if the ASCII character 'c' may be part of a number that strtol() or
// strtod() accept: digits, letters (hex digits, prefixes, exponents, inf, nan),
// signs, the decimal point and nan(n-char-sequence)
static bool _is_num_char(wchar_t c)
{
    return (c < 0x80 && (isalnum((int)c) || c == '+' || c == '-' || c == '.' || c == '(' || c == ')' || c == '_')) ? true : false;
}

// The number syntax of the wcstoX() functions is pure ASCII. Skips the leading
// white space of 'ws' and returns a NUL-terminated narrow copy of the following
// characters that may be part of a number. '*pstart' receives the address of
// the first copied wide character. Each narrow character corresponds to one
// wide character. So an end pointer into the copy maps back to the wide string.
// The copy is stored in 'buf' if it fits and in a malloc()'d block otherwise.
// Returns NULL with errno set to ENOMEM if the memory can't be allocated.
char * _Nullable __wcs_numstr(const wchar_t * _Nonnull ws, char * _Nonnull buf, size_t bufsize, const wchar_t * _Nonnull * _Nonnull pstart)
{
    // The "C" locale white space is ASCII
    while (*ws < 0x80 && isspace((int)*ws)) {
        ws++;
    }
    *pstart = ws;

    size_t len = 0;
    while (_is_num_char(ws[len])) {
        len++;
    }

    char* str = (len < bufsize) ? buf : malloc(len + 1);
    if (str) {
        for (size_t i = 0; i < len; i++) {
            str[i] = (char)ws[i];
        }
        str[len] = '\0';
    }
    return str;
}

void __wcs_numstr_free(char * _Nonnull str, char * _Nonnull buf)
{
    if (str != buf) {
        free(str);
    }
}
