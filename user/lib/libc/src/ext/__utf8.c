//
//  __utf8.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <ext/__utf8.h>


bool __utf8_isvalidcp(uint32_t cp)
{
    return (cp <= __UTF8_MAX_CP && (cp < 0xd800u || cp > 0xdfffu)) ? true : false;
}

// Returns true if 'b' is a valid second byte of the character that starts with
// 'lead'. This rejects overlong encodings, surrogates and code points beyond
// U+10FFFF as early as possible (RFC 3629, section 4)
static bool _is_valid_second(unsigned char lead, unsigned char b)
{
    switch (lead) {
        case 0xe0:  return (b >= 0xa0 && b <= 0xbf);    // no overlong 3 byte form
        case 0xed:  return (b >= 0x80 && b <= 0x9f);    // no surrogates
        case 0xf0:  return (b >= 0x90 && b <= 0xbf);    // no overlong 4 byte form
        case 0xf4:  return (b >= 0x80 && b <= 0x8f);    // <= U+10FFFF
        default:    return __utf8_iscont(b);
    }
}

int __utf8_decode(__utf8_state_t* _Nonnull _Restrict st, const char* _Nonnull _Restrict s, size_t n, uint32_t* _Nonnull _Restrict pcp)
{
    const unsigned char* p = (const unsigned char*)s;
    int nconsumed = 0;

    // Start a new character
    if (st->seen == 0) {
        const unsigned char b = *p++;

        nconsumed++;
        if (b < 0x80) {
            *pcp = b;
            return 1;
        }
        else if (b >= 0xc2 && b <= 0xdf) {
            st->need = 2;
            st->cp = b & 0x1f;
        }
        else if (b >= 0xe0 && b <= 0xef) {
            st->need = 3;
            st->cp = b & 0x0f;
        }
        else if (b >= 0xf0 && b <= 0xf4) {
            st->need = 4;
            st->cp = b & 0x07;
        }
        else {
            // Continuation byte, overlong 2 byte form (0xc0, 0xc1) or > U+10FFFF
            __utf8_state_init(st);
            return __UTF8_INVALID;
        }
        st->lead = b;
        st->seen = 1;
        n--;
    }


    // Continuation bytes
    while (n > 0) {
        const unsigned char b = *p++;

        nconsumed++;
        n--;

        const bool ok = (st->seen == 1) ? _is_valid_second(st->lead, b) : __utf8_iscont(b);
        if (!ok) {
            __utf8_state_init(st);
            return __UTF8_INVALID;
        }

        st->cp = (st->cp << 6) | (b & 0x3f);
        st->seen++;

        if (st->seen == st->need) {
            *pcp = st->cp;
            __utf8_state_init(st);
            return nconsumed;
        }
    }

    return __UTF8_INCOMPLETE;
}

int __utf8_encode(uint32_t cp, char* _Nonnull s)
{
    unsigned char* p = (unsigned char*)s;

    if (cp < 0x80) {
        p[0] = (unsigned char)cp;
        return 1;
    }
    else if (cp < 0x800) {
        p[0] = (unsigned char)(0xc0 | (cp >> 6));
        p[1] = (unsigned char)(0x80 | (cp & 0x3f));
        return 2;
    }
    else if (cp < 0x10000) {
        if (cp >= 0xd800u && cp <= 0xdfffu) {
            return __UTF8_INVALID;
        }
        p[0] = (unsigned char)(0xe0 | (cp >> 12));
        p[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3f));
        p[2] = (unsigned char)(0x80 | (cp & 0x3f));
        return 3;
    }
    else if (cp <= __UTF8_MAX_CP) {
        p[0] = (unsigned char)(0xf0 | (cp >> 18));
        p[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3f));
        p[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3f));
        p[3] = (unsigned char)(0x80 | (cp & 0x3f));
        return 4;
    }
    else {
        return __UTF8_INVALID;
    }
}
