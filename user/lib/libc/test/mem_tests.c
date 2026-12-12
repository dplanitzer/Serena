//
//  mem_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 1/10/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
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


void mem_test(int argc, char *argv[])
{
    const size_t MEMBLK_SIZE = 32*1024;
    char* p = calloc(MEMBLK_SIZE, 1);

    // memset, aligned p, 1 byte
    memset(p + 16, 0xaa, 1);
    assert_true(has_value(p, 0, 16));
    assert_true(has_value(p + 16, 0xaa, 1));
    assert_true(has_value(p + 16 + 1, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memset, aligned p, 33 byte
    memset(p + 16, 0xaa, 33);
    assert_true(has_value(p, 0, 16));
    assert_true(has_value(p + 16, 0xaa, 33));
    assert_true(has_value(p + 16 + 33, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memset, aligned p, 64 byte
    memset(p + 16, 0xaa, 64);
    assert_true(has_value(p, 0, 16));
    assert_true(has_value(p + 16, 0xaa, 64));
    assert_true(has_value(p + 16 + 64, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memset, UNaligned p, 1 byte
    memset(p + 15, 0xaa, 1);
    assert_true(has_value(p, 0, 15));
    assert_true(has_value(p + 15, 0xaa, 1));
    assert_true(has_value(p + 15 + 1, 0, 15));
    memset(p, 0, MEMBLK_SIZE);


    // memset, UNaligned p, 33 byte
    memset(p + 15, 0xaa, 33);
    assert_true(has_value(p, 0, 15));
    assert_true(has_value(p + 15, 0xaa, 33));
    assert_true(has_value(p + 15 + 33, 0, 15));
    memset(p, 0, MEMBLK_SIZE);


    // memset, UNaligned p, 64 byte
    memset(p + 15, 0xaa, 64);
    assert_true(has_value(p, 0, 15));
    assert_true(has_value(p + 15, 0xaa, 64));
    assert_true(has_value(p + 15 + 64, 0, 15));
    memset(p, 0, MEMBLK_SIZE);


    // memcpy, aligned p, 1 byte
    memcpy(p + 16, "1", 1);
    assert_true(has_value(p, 0, 16));
    assert_int_eq(0, memcmp(p + 16, "1", 1));
    assert_true(has_value(p + 16 + 1, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memcpy, aligned p, 33 byte
    memcpy(p + 16, "123456789012345678901234567890123", 33);
    assert_true(has_value(p, 0, 16));
    assert_int_eq(0, memcmp(p + 16, "123456789012345678901234567890123", 33));
    assert_true(has_value(p + 16 + 33, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memcpy, aligned p, 32 byte
    memcpy(p + 16, "12345678901234567890123456789012", 32);
    assert_true(has_value(p, 0, 16));
    assert_int_eq(0, memcmp(p + 16, "12345678901234567890123456789012", 32));
    assert_true(has_value(p + 16 + 32, 0, 16));
    memset(p, 0, MEMBLK_SIZE);


    // memcpy, UNaligned p, 1 byte
    memcpy(p + 15, "1", 1);
    assert_true(has_value(p, 0, 15));
    assert_int_eq(0, memcmp(p + 15, "1", 1));
    assert_true(has_value(p + 15 + 1, 0, 15));
    memset(p, 0, MEMBLK_SIZE);


    // memcpy, UNaligned p, 33 byte
    memcpy(p + 15, "123456789012345678901234567890123", 33);
    assert_true(has_value(p, 0, 15));
    assert_int_eq(0, memcmp(p + 15, "123456789012345678901234567890123", 33));
    assert_true(has_value(p + 15 + 33, 0, 15));
    memset(p, 0, MEMBLK_SIZE);


    // memcpy, UNaligned p, 32 byte
    memcpy(p + 15, "12345678901234567890123456789012", 32);
    assert_true(has_value(p, 0, 15));
    assert_int_eq(0, memcmp(p + 15, "12345678901234567890123456789012", 32));
    assert_true(has_value(p + 15 + 32, 0, 15));
    memset(p, 0, MEMBLK_SIZE);

    free(p);
}


// Checks memcpy() for every combination of source alignment, destination
// alignment and byte count. Equal alignments exercise the word copy, unequal
// ones the byte copy. The bytes in front of and behind the destination must
// stay 0 and the source must not change.
void memcpy_test(int argc, char *argv[])
{
    const size_t MEMBLK_SIZE = 256;
    const size_t GUARD_SIZE = 16;
    const size_t MAX_COUNT = 40;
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
    const size_t MAX_COUNT = 40;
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
