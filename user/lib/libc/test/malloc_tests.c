// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "asserts.h"

// Gross size of a block with a 100 byte payload: 8 byte header + 100 bytes +
// 8 byte trailer
#define BLK_GROSS   116
#define BLK_NET     100


static void fill(char* p, size_t n, char ch)
{
    memset(p, ch, n);
}

static bool check(const char* p, size_t n, char ch)
{
    for (size_t i = 0; i < n; i++) {
        if (p[i] != ch) {
            return false;
        }
    }
    return true;
}

// Allocates three adjacent blocks a, b, c followed by a guard block. Returns
// false if the blocks didn't end up next to each other.
static bool alloc3(char** a, char** b, char** c, char** g)
{
    *a = malloc(BLK_NET);
    *b = malloc(BLK_NET);
    *c = malloc(BLK_NET);
    *g = malloc(16);
    assert_not_null(*a);
    assert_not_null(*b);
    assert_not_null(*c);
    assert_not_null(*g);

    return (*b == *a + BLK_GROSS && *c == *b + BLK_GROSS);
}


void malloc_test(int argc, char *argv[])
{
    char *a, *b, *c, *g, *p, *q;


    // malloc(0) returns unique, aligned minimum-size blocks
    p = malloc(0);
    q = malloc(0);
    assert_not_null(p);
    assert_not_null(q);
    assert_true(p != q);
    assert_int_eq(0, (uintptr_t)p & 3);
    free(p);
    free(q);


    // free() merges adjacent free blocks. a, b, c were allocated first-fit, so
    // there is no earlier free block that could hold all three. A request for
    // the size of all three blocks must return 'a' if they were merged.
    if (alloc3(&a, &b, &c, &g)) {
        // b has free blocks on both sides
        free(a);
        free(c);
        free(b);
        p = malloc(3*BLK_GROSS - 16);
        assert_ptr_eq(a, p);
        free(p);
        free(g);

        // a has a free successor, c has a free predecessor
        assert_true(alloc3(&a, &b, &c, &g));
        free(b);
        free(a);
        free(c);
        p = malloc(3*BLK_GROSS - 16);
        assert_ptr_eq(a, p);
        free(p);
        free(g);
    }
    else {
        puts("malloc: blocks not adjacent; skipping the merge tests");
        free(a);
        free(b);
        free(c);
        free(g);
    }


    // realloc() grows a block in place if a free block follows it
    if (alloc3(&a, &b, &c, &g)) {
        fill(a, BLK_NET, 'a');
        free(b);
        p = realloc(a, 2*BLK_NET);
        assert_ptr_eq(a, p);
        assert_true(check(p, BLK_NET, 'a'));
        free(p);
        free(c);
        free(g);
    }
    else {
        free(a);
        free(b);
        free(c);
        free(g);
    }


    // realloc() moves a block if it can't grow it in place and keeps the data
    a = malloc(BLK_NET);
    g = malloc(16);
    assert_not_null(a);
    assert_not_null(g);
    fill(a, BLK_NET, 'm');
    p = realloc(a, 1000);
    assert_not_null(p);
    assert_true(check(p, BLK_NET, 'm'));

    // shrinking and realloc(p, 0) keep the block
    q = realloc(p, 10);
    assert_ptr_eq(p, q);
    assert_true(check(q, 10, 'm'));
    q = realloc(p, 0);
    assert_ptr_eq(p, q);
    free(q);
    free(g);


    // calloc() zeroes the memory and detects an overflowing size
    p = calloc(10, 4);
    assert_not_null(p);
    assert_true(check(p, 40, 0));
    free(p);

    errno = 0;
    assert_null(calloc(SIZE_MAX / 2 + 1, 2));
    assert_int_eq(ENOMEM, errno);


    // Allocations bigger than the initial heap make the heap grow
    p = malloc(100 * 1024);
    assert_not_null(p);
    p[0] = 1;
    p[100 * 1024 - 1] = 2;
    q = malloc(200 * 1024);
    assert_not_null(q);
    q[200 * 1024 - 1] = 3;
    assert_int_eq(1, p[0]);
    assert_int_eq(2, p[100 * 1024 - 1]);
    free(q);
    free(p);
}


#define NUM_BLOCKS  100
#define NUM_ROUNDS  10000

// Most blocks are small and a few are big, like in a real program
static size_t random_size(unsigned int* seed)
{
    const int r = rand_r(seed);

    switch (r & 15) {
        case 0:     return (r >> 4) % 4000;
        case 1:
        case 2:     return (r >> 4) % 500;
        default:    return (r >> 4) % 70;
    }
}

// Allocates, resizes and frees blocks in random order. Every block is filled with
// a value that depends on its index. Blocks that overlap each other or the data
// structures of the allocator are detected because of this.
void malloc_random_test(int argc, char *argv[])
{
    static char* ptr[NUM_BLOCKS];
    static size_t size[NUM_BLOCKS];
    unsigned int seed = 1234;

    for (int i = 0; i < NUM_ROUNDS; i++) {
        const int k = rand_r(&seed) % NUM_BLOCKS;
        const size_t newSize = random_size(&seed);

        if (!check(ptr[k], size[k], (char)k)) {
            Assert(__func__, __LINE__, "round: %d, block: %d", i, k);
        }

        if (ptr[k] == NULL) {
            ptr[k] = malloc(newSize);
            assert_not_null(ptr[k]);
            size[k] = newSize;
        }
        else if ((rand_r(&seed) & 3) == 0) {
            const size_t oldSize = size[k];

            ptr[k] = realloc(ptr[k], newSize);
            assert_not_null(ptr[k]);
            size[k] = newSize;
            if (!check(ptr[k], (oldSize < newSize) ? oldSize : newSize, (char)k)) {
                Assert(__func__, __LINE__, "realloc, round: %d, block: %d", i, k);
            }
        }
        else {
            free(ptr[k]);
            ptr[k] = NULL;
            size[k] = 0;
        }

        assert_int_eq(0, (uintptr_t)ptr[k] & 3);
        fill(ptr[k], size[k], (char)k);
    }

    for (int k = 0; k < NUM_BLOCKS; k++) {
        if (!check(ptr[k], size[k], (char)k)) {
            Assert(__func__, __LINE__, "end, block: %d", k);
        }
        free(ptr[k]);
    }
}
