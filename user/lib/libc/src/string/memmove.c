//
//  memmove.c
//  libsc
//
//  Created by Dietmar Planitzer on 3/14/21.
//  Copyright © 2021 Dietmar Planitzer. All rights reserved.
//

#include "__string.h"


// Optimized version of memcpy_rev() which requires that 'src' and 'dst' pointers
// are aligned the same way. Meaning that
// (src & WORD_SIZMASK) == (dst & WORD_SIZMASK)
// holds true.
static void memcpy_opt_rev(void* _Nonnull dst, const void* _Nonnull src, size_t n)
{
    uint8_t* p = (uint8_t*)dst + n;
    const uint8_t* ps = (const uint8_t*)src + n;
    const uint8_t* const pe = (uint8_t*)dst;
  
    // Align to the next natural word size boundary
    const size_t n_mod_bytes = (uintptr_t)p & WORD_SIZMASK;
    if (n_mod_bytes > 0) {
        do {
            *(--p) = *(--ps);
        } while ((uintptr_t)p & WORD_SIZMASK);

        n -= n_mod_bytes;
    }


    // We know that we can do at least one natural word size op at this point.
    // Unroll by a factor of 4 whenever possible
    uword_t* pw = (uword_t*)p;
    const uword_t* psw = (const uword_t*)ps;
    const uword_t* const pew = pw - (n >> WORD_SHIFT);
    size_t n_4s = (uintptr_t)(pw - pew) >> 2;
    while (n_4s > 0) {
        *(--pw) = *(--psw);
        *(--pw) = *(--psw);
        *(--pw) = *(--psw);
        *(--pw) = *(--psw);
        n_4s--;
    }
    while (pw > pew) {
        *(--pw) = *(--psw);
    }


    // Write the remaining bytes
    p = (uint8_t*)pw;
    ps = (const uint8_t*)psw;
    while (p > pe) {
        *(--p) = *(--ps);
    }
}

static void* _Nonnull memcpy_rev(void* _Nonnull dst, const void* _Nonnull src, size_t n)
{
    if (src == dst || n == 0) {
        return dst;
    }


    // Use the optimized version whenever possible
    if (n >= 2*WORD_SIZE && ((uintptr_t)src & WORD_SIZMASK) == ((uintptr_t)dst & WORD_SIZMASK)) {
        memcpy_opt_rev(dst, src, n);
        return dst;
    }


    // 8bit reverse copy
    uint8_t* p = (uint8_t*)dst + n;
    const uint8_t* ps = (const uint8_t*)src + n;
    const uint8_t* const pe = dst;

    size_t n_4s = n >> 2;
    while(n_4s > 0) {
        *(--p) = *(--ps);
        *(--p) = *(--ps);
        *(--p) = *(--ps);
        *(--p) = *(--ps);
        n_4s--;
    }

    while(p > pe) {
        *(--p) = *(--ps);
    }

    return dst;
}

// Copies 'n' contiguous bytes in memory from 'src' to 'dst'. The source and
// destination regions may overlap. The standard memcpy() is used whenever the
// regions do not overlap. Overlapping regions are handled by copy functions
// that do not declare their parameters restrict. Addresses are compared as
// integers because relational comparisons of pointers to unrelated objects are
// undefined in C.
void* _Nonnull memmove(void* _Nonnull dst, const void* _Nonnull src, size_t n)
{
    const uintptr_t d = (uintptr_t)dst;
    const uintptr_t s = (uintptr_t)src;

    if (n == 0 || d == s) {
        return dst;
    }

    if (d < s) {
        if (s - d >= n) {
            // Disjoint: 'dst' lies entirely below 'src'
            memcpy(dst, src, n);
        }
        else {
            // Overlap with 'dst' below 'src': copy front to back
            __memcpy_fwd(dst, src, n);
        }
    }
    else {
        if (d - s >= n) {
            // Disjoint: 'dst' lies entirely above 'src'
            memcpy(dst, src, n);
        }
        else {
            // Overlap with 'dst' above 'src': copy back to front
            memcpy_rev(dst, src, n);
        }
    }

    return dst;
}
