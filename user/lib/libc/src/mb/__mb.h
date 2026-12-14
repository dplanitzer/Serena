//
//  __mb.h
//  libc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef ___MB_H
#define ___MB_H 1

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <wchar.h>
#include <ext/__utf8.h>

// The multibyte encoding of all locales is UTF-8 and a wchar_t holds a UTF-32
// code point. An mbstate_t holds the state of the UTF-8 decoder. The uchar.h
// functions additionally keep a pending UTF-16 surrogate or pending UTF-8 code
// units in it.
typedef struct __mb_state {
    __utf8_state_t  utf8;           // must be the first field
    unsigned short  surrogate;      // pending surrogate (mbrtoc16, c16rtomb); 0 if none
    unsigned char   npending;       // number of pending UTF-8 code units (mbrtoc8)
    unsigned char   ipending;       // index of the next pending UTF-8 code unit
    unsigned char   units[4];       // pending UTF-8 code units
} __mb_state_t;

__STATIC_ASSERT(sizeof(__mb_state_t) <= sizeof(mbstate_t), mb_state_fits_into_mbstate);

#define __mbstate_as_utf8(__ps) \
((__utf8_state_t*)(__ps))

#define __mbstate_as_mb(__ps) \
((__mb_state_t*)(__ps))

// Code units stored for a character whose bytes were consumed earlier
#define __MB_STORED_PENDING ((size_t)-3)

#endif /* ___MB_H */
