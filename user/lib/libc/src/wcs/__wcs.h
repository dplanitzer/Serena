//
//  __wcs.h
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef ___WCS_H
#define ___WCS_H 1

#include <wchar.h>

// Narrow copy of the number at the start of a wide string. See __wcs_numstr()
#define __WCS_NUMBUF_SIZE   64

extern char * _Nullable __wcs_numstr(const wchar_t * _Nonnull ws, char * _Nonnull buf, size_t bufsize, const wchar_t * _Nonnull * _Nonnull pstart);
extern void __wcs_numstr_free(char * _Nonnull str, char * _Nonnull buf);

// Maps the end pointer of the narrow conversion back to the wide string
#define __wcs_numend(__nptr, __start, __str, __end) \
(((__end) == (__str)) ? (wchar_t*)(__nptr) : (wchar_t*)((__start) + ((__end) - (__str))))

#endif /* ___WCS_H */
