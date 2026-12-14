//
//  qsort.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 8/21/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <_sortsearch.h>
#include <stddef.h>
#include <stdint.h>

typedef int (*compare_to_t)(const void* _Nonnull, const void* _Nonnull);
typedef void (*swap_t)(void* _Nonnull, void* _Nonnull, size_t);

// Partitions with fewer elements are sorted with insertion sort
#define INSERTION_SORT_THRESHOLD    8

// The 32 bit swaps are used if the array address has these low bits cleared
// and the element size is a multiple of 4. The 68020 and newer CPUs access 32
// bit values efficiently at any even address. Other CPUs may need a 4 byte
// alignment.
#if defined(__M68K__)
#define SWAP_4B_ALIGN_MASK  0x01
#else
#define SWAP_4B_ALIGN_MASK  0x03
#endif


static void __swap_1b(void* _Nonnull a, void* _Nonnull b, size_t size)
{
    uint8_t* p1 = a;
    uint8_t* p2 = b;

    if (p1 != p2) {
        while (size-- > 0) {
            const uint8_t tmp = *p1;

            *p1 = *p2;
            *p2 = tmp;
            p1++; p2++;
        }
    }
}

static void __swap_4b(void* _Nonnull a, void* _Nonnull b, size_t size)
{
    uint32_t* p1 = a;
    uint32_t* p2 = b;

    if (p1 != p2) {
        size_t size4 = size >> 2;

        while (size4-- > 0) {
            const uint32_t tmp = *p1;

            *p1 = *p2;
            *p2 = tmp;
            p1++; p2++;
        }
    }
}

static void __swap_4b_exactly(void* _Nonnull a, void* _Nonnull b, size_t size)
{
    uint32_t* p1 = a;
    uint32_t* p2 = b;
    const uint32_t tmp = *p1;

    *p1 = *p2;
    *p2 = tmp;
}


// Sorts the elements [lo, hi] with insertion sort
static void __isort(uint8_t* _Nonnull base, size_t lo, size_t hi, size_t size, compare_to_t comp, swap_t swap)
{
    for (size_t i = lo + 1; i <= hi; i++) {
        for (size_t j = i; j > lo; j--) {
            uint8_t* a = base + (j - 1) * size;
            uint8_t* b = a + size;

            if (comp(a, b) <= 0) {
                break;
            }
            swap(a, b, size);
        }
    }
}

// Moves the median of the first, middle and last element of [lo, hi] to 'lo'
// where __partition() expects the pivot. Sorted and reverse sorted input is
// partitioned evenly this way.
static void __median3(uint8_t* _Nonnull base, size_t lo, size_t hi, size_t size, compare_to_t comp, swap_t swap)
{
    uint8_t* l = base + lo * size;
    uint8_t* m = base + (lo + (hi - lo) / 2) * size;
    uint8_t* h = base + hi * size;

    if (comp(m, l) < 0) {
        swap(m, l, size);
    }
    if (comp(h, l) < 0) {
        swap(h, l, size);
    }
    if (comp(h, m) < 0) {
        swap(h, m, size);
    }
    // l <= m <= h
    swap(l, m, size);
}

// Based on "Basic Quicksort" from the book Algorithms 4th Edition by Robert
// Sedgewick and Kevin Wayne, pages 299ff. The pivot is the element at 'lo'.
// Returns its final index. Elements equal to the pivot stop both scans which
// splits arrays with many equal elements evenly.
static size_t __partition(uint8_t* _Nonnull base, size_t lo, size_t hi, size_t size, compare_to_t comp, swap_t swap)
{
    size_t i = lo, j = hi + 1;
    uint8_t* v = base + lo * size;

    for (;;) {
        while (comp(base + (++i) * size, v) < 0) {
            if (i == hi) {
                break;
            }
        }
        while (comp(v, base + (--j) * size) < 0) {
            if (j == lo) {
                break;
            }
        }

        if (i >= j) {
            break;
        }
        swap(base + i * size, base + j * size, size);
    }

    swap(base + lo * size, base + j * size, size);
    return j;
}

// Sorts the elements [lo, hi]. Recurses into the smaller partition and loops
// over the larger one. This limits the recursion depth to log2(count) levels
// for any input.
static void __qsort(uint8_t* _Nonnull base, size_t lo, size_t hi, size_t size, compare_to_t comp, swap_t swap)
{
    while (hi > lo) {
        if (hi - lo < INSERTION_SORT_THRESHOLD) {
            __isort(base, lo, hi, size, comp, swap);
            return;
        }

        __median3(base, lo, hi, size, comp, swap);
        const size_t j = __partition(base, lo, hi, size, comp, swap);

        if (j - lo < hi - j) {
            if (j > lo) {
                __qsort(base, lo, j - 1, size, comp, swap);
            }
            lo = j + 1;
        }
        else {
            if (j < hi) {
                __qsort(base, j + 1, hi, size, comp, swap);
            }
            if (j == lo) {
                return;
            }
            hi = j - 1;
        }
    }
}


void qsort(void * _Nonnull values, size_t count, size_t size, int (* _Nonnull comp)(const void * _Nonnull, const void * _Nonnull))
{
    if (count > 1 && size > 0 && comp && values) {
        swap_t swap;

        if (((uintptr_t)values & SWAP_4B_ALIGN_MASK) == 0 && (size & 0x03) == 0) {
            swap = (size == 4) ? __swap_4b_exactly : __swap_4b;
        }
        else {
            swap = __swap_1b;
        }

        __qsort(values, 0, count - 1, size, comp, swap);
    }
}
