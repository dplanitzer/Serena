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
// code point. An mbstate_t holds the state of the UTF-8 decoder.
__STATIC_ASSERT(sizeof(__utf8_state_t) <= sizeof(mbstate_t), utf8_state_fits_into_mbstate);

#define __mbstate_as_utf8(__ps) \
((__utf8_state_t*)(__ps))

#endif /* ___MB_H */
