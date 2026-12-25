// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "asserts.h"


static bool has_value(char* p, char ch, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (*p++ != ch) {
            return false;
        }
    }

    return true;
}

// Returns the pattern byte for index 'i'. The pattern never contains a 0 byte
// so that it can be told apart from the zero-filled guard areas.
static char pattern_at(size_t i)
{
    return (char)('A' + (i % 26));
}

// Fills 'count' bytes at 'p' with the pattern, starting at pattern index 0.
static void fill_pattern(char* p, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        *p++ = pattern_at(i);
    }
}

// Returns true if the 'count' bytes at 'p' hold the pattern, starting at
// pattern index 'first'.
static bool has_pattern(char* p, size_t first, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (*p++ != pattern_at(first + i)) {
            return false;
        }
    }

    return true;
}


// Checks memcmp() for equal regions and for regions that differ in a single
// byte at every possible position. The differing byte is 0x80, which is larger
// than any pattern byte if the bytes are compared as unsigned char as the C
// standard requires.
void memcmp_test(int argc, char *argv[])
{
    char lhs[40];
    char rhs[40];
    const size_t MAX_COUNT = sizeof(lhs);

    fill_pattern(lhs, MAX_COUNT);
    fill_pattern(rhs, MAX_COUNT);

    for (size_t count = 0; count <= MAX_COUNT; count++) {
        if (memcmp(lhs, rhs, count) != 0) {
            Assert(__func__, __LINE__, "equal, count: %d", (int)count);
        }

        for (size_t i = 0; i < count; i++) {
            rhs[i] = (char)0x80;

            if (memcmp(lhs, rhs, count) >= 0
                || memcmp(rhs, lhs, count) <= 0
                || memcmp(lhs, rhs, i) != 0) {
                Assert(__func__, __LINE__, "count: %d, diff at: %d", (int)count, (int)i);
            }
            rhs[i] = pattern_at(i);
        }
    }
}


// Checks memcpy() for every combination of source alignment, destination
// alignment and byte count. The byte counts cover several rounds of the unrolled
// loop. The bytes in front of and behind the destination must stay 0 and the
// source must not change.
void memcpy_test(int argc, char *argv[])
{
    const size_t MEMBLK_SIZE = 256;
    const size_t GUARD_SIZE = 16;
    const size_t MAX_COUNT = 70;
    char* p = calloc(MEMBLK_SIZE, 1);

    for (size_t salign = 0; salign < 4; salign++) {
        for (size_t dalign = 0; dalign < 4; dalign++) {
            for (size_t count = 0; count <= MAX_COUNT; count++) {
                char* src = p + GUARD_SIZE + salign;
                char* dst = p + MEMBLK_SIZE / 2 + dalign;

                fill_pattern(src, count);
                void* r = memcpy(dst, src, count);

                if (r != dst
                    || !has_pattern(src, 0, count)
                    || !has_value(dst - GUARD_SIZE, 0, GUARD_SIZE)
                    || !has_pattern(dst, 0, count)
                    || !has_value(dst + count, 0, GUARD_SIZE)) {
                    Assert(__func__, __LINE__, "salign: %d, dalign: %d, count: %d", (int)salign, (int)dalign, (int)count);
                }
                memset(p, 0, MEMBLK_SIZE);
            }
        }
    }

    free(p);
}


// Checks memmove() with overlapping and non-overlapping source and destination
// regions in both directions. Every combination of shift distance, source
// alignment and byte count is tested. The bytes in front of and behind the
// touched area must stay 0 and the bytes of the source region that are not
// overwritten must keep their original values.
void memmove_test(int argc, char *argv[])
{
    const size_t MEMBLK_SIZE = 256;
    const size_t GUARD_SIZE = 16;
    const size_t MAX_SHIFT = 9;
    const size_t MAX_COUNT = 70;
    static const size_t shifts[] = {1, 2, 3, 4, 5, 8, 9};
    const size_t nshifts = sizeof(shifts) / sizeof(shifts[0]);
    char* p = calloc(MEMBLK_SIZE, 1);


    // memmove, overlapping, dst > src, same alignment, 11 bytes. Regression
    // test for the reverse copy writing 1 byte in front of 'dst'
    fill_pattern(p + 17, 11);
    memmove(p + 21, p + 17, 11);
    assert_true(has_value(p, 0, 17));
    assert_true(has_pattern(p + 17, 0, 4));
    assert_true(has_pattern(p + 21, 0, 11));
    assert_true(has_value(p + 21 + 11, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memmove, dst > src. Overlapping if shift < count, disjoint otherwise
    for (size_t si = 0; si < nshifts; si++) {
        const size_t shift = shifts[si];

        for (size_t align = 0; align < 4; align++) {
            for (size_t count = 1; count <= MAX_COUNT; count++) {
                char* src = p + GUARD_SIZE + align;
                char* dst = src + shift;

                fill_pattern(src, count);
                memmove(dst, src, count);

                const size_t nkept = (shift < count) ? shift : count;
                if (!has_value(p, 0, GUARD_SIZE + align)
                    || !has_pattern(src, 0, nkept)
                    || !has_value(src + nkept, 0, shift - nkept)
                    || !has_pattern(dst, 0, count)
                    || !has_value(dst + count, 0, GUARD_SIZE)) {
                    Assert(__func__, __LINE__, "dst > src, shift: %d, align: %d, count: %d", (int)shift, (int)align, (int)count);
                }
                memset(p, 0, MEMBLK_SIZE);
            }
        }
    }


    // memmove, dst < src. Overlapping if shift < count, disjoint otherwise
    for (size_t si = 0; si < nshifts; si++) {
        const size_t shift = shifts[si];

        for (size_t align = 0; align < 4; align++) {
            for (size_t count = 1; count <= MAX_COUNT; count++) {
                char* src = p + GUARD_SIZE + MAX_SHIFT + align;
                char* dst = src - shift;

                fill_pattern(src, count);
                memmove(dst, src, count);

                const size_t nkept = (shift < count) ? shift : count;
                if (!has_value(p, 0, dst - p)
                    || !has_pattern(dst, 0, count)
                    || !has_value(dst + count, 0, shift - nkept)
                    || !has_pattern(src + count - nkept, count - nkept, nkept)
                    || !has_value(src + count, 0, GUARD_SIZE)) {
                    Assert(__func__, __LINE__, "dst < src, shift: %d, align: %d, count: %d", (int)shift, (int)align, (int)count);
                }
                memset(p, 0, MEMBLK_SIZE);
            }
        }
    }

    free(p);
}


// Checks memset() for every combination of fill value, destination alignment and
// byte count. The byte counts cover several rounds of the unrolled loop. The bytes
// in front of and behind the destination must not change. Only the lowest byte of
// the fill value counts.
void memset_test(int argc, char *argv[])
{
    static const int fill[] = {0xaa, 0, -1, 0x1234, 0x100};
    const size_t nfill = sizeof(fill) / sizeof(fill[0]);
    const size_t MEMBLK_SIZE = 144;
    const size_t GUARD_SIZE = 16;
    const size_t MAX_COUNT = 100;
    const char GUARD = 0x55;
    char* p = malloc(MEMBLK_SIZE);

    assert_not_null(p);
    for (size_t i = 0; i < MEMBLK_SIZE; i++) {
        p[i] = GUARD;
    }

    for (size_t f = 0; f < nfill; f++) {
        for (size_t align = 0; align < 4; align++) {
            for (size_t count = 0; count <= MAX_COUNT; count++) {
                char* dst = p + GUARD_SIZE + align;
                void* r = memset(dst, fill[f], count);

                if (r != dst
                    || !has_value(p, GUARD, GUARD_SIZE + align)
                    || !has_value(dst, (char)fill[f], count)
                    || !has_value(dst + count, GUARD, GUARD_SIZE)) {
                    Assert(__func__, __LINE__, "fill: %d, align: %d, count: %d", fill[f], (int)align, (int)count);
                }

                for (size_t i = 0; i < count; i++) {
                    dst[i] = GUARD;
                }
            }
        }
    }

    free(p);
}
