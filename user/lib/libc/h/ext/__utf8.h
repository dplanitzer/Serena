//
//  __utf8.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __EXT_UTF8_H
#define __EXT_UTF8_H 1

#include <_cmndef.h>
#include <_size.h>
#include <stdbool.h>
#include <stdint.h>

__CPP_BEGIN

// Small UTF-8 helpers that are shared by the C99 multibyte functions (libc) and
// the kernel (libsc). They implement the UTF-8 rules (RFC 3629) in one place:
// a code point is a Unicode scalar value in the range U+0000 - U+10FFFF without
// the surrogates U+D800 - U+DFFF. Overlong encodings are invalid.

// Maximum number of bytes of a UTF-8 encoded code point
#define __UTF8_MAX  4

// Largest Unicode code point
#define __UTF8_MAX_CP   0x10ffffu


// Results of __utf8_decode() besides a byte count
#define __UTF8_INVALID      (-1)    /* invalid byte sequence */
#define __UTF8_INCOMPLETE   (-2)    /* the bytes are a valid but incomplete character */


// Decoder state. Holds an incomplete character between two calls of
// __utf8_decode(). All zero bits is the initial state.
typedef struct __utf8_state {
    uint32_t        cp;     // code point bits collected so far
    unsigned char   lead;   // lead byte of the incomplete character; 0 if none
    unsigned char   need;   // total number of bytes of the character
    unsigned char   seen;   // number of bytes of the character seen so far
    unsigned char   reserved;
} __utf8_state_t;

#define __utf8_state_init(__st) \
do { (__st)->cp = 0; (__st)->lead = 0; (__st)->need = 0; (__st)->seen = 0; (__st)->reserved = 0; } while (0)

// True if no incomplete character is pending
#define __utf8_state_isinitial(__st) \
((__st)->seen == 0)

// True if 'b' is a continuation byte (10xxxxxx)
#define __utf8_iscont(b) \
(((unsigned char)(b) & 0xc0) == 0x80)


// Decodes the next character from the 'n' bytes at 's' and continues an
// incomplete character from 'st'. Returns:
// 1 - 4: number of bytes consumed from 's' to complete the character. The
//        code point is stored in '*pcp' and 'st' is in the initial state again
// __UTF8_INCOMPLETE: all 'n' bytes were consumed and are a valid beginning of
//        a character. 'st' holds them
// __UTF8_INVALID: the bytes aren't valid UTF-8. 'st' is in the initial state
// 'n' must be > 0. A NUL byte decodes to the code point 0 and returns 1.
extern int __utf8_decode(__utf8_state_t* _Nonnull _Restrict st, const char* _Nonnull _Restrict s, size_t n, uint32_t* _Nonnull _Restrict pcp);

// Encodes the code point 'cp' as UTF-8 into 's' which must have room for at
// least __UTF8_MAX bytes. Returns the number of bytes (1 - 4) or __UTF8_INVALID
// if 'cp' is a surrogate or > U+10FFFF.
extern int __utf8_encode(uint32_t cp, char* _Nonnull s);

// Returns true if 'cp' is a Unicode scalar value that UTF-8 can encode
extern bool __utf8_isvalidcp(uint32_t cp);

__CPP_END

#endif /* __EXT_UTF8_H */
