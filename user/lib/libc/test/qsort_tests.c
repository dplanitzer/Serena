//
//  qsort_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <stdbool.h>
#include <stdlib.h>
#include "asserts.h"

#define N   3000

static int gValues[N];

// An element size that isn't a multiple of 4 (byte swaps)
typedef struct rec3 {
    char    key;
    char    pad[2];
} rec3_t;


static int cmp_int(const void* a, const void* b)
{
    const int x = *(const int*)a;
    const int y = *(const int*)b;

    return (x < y) ? -1 : ((x > y) ? 1 : 0);
}

static int cmp_rec3(const void* a, const void* b)
{
    return ((const rec3_t*)a)->key - ((const rec3_t*)b)->key;
}

static bool is_sorted(const int* p, int n)
{
    for (int i = 1; i < n; i++) {
        if (p[i - 1] > p[i]) {
            return false;
        }
    }
    return true;
}


void qsort_test(int argc, char *argv[])
{
    #if 0
    unsigned int seed = 1;


    // Random, sorted, reverse sorted and all equal input. The sorted cases used
    // to recurse N levels deep
    for (int i = 0; i < N; i++) {
        gValues[i] = rand_r(&seed) % 1000;
    }
    qsort(gValues, N, sizeof(int), cmp_int);
    assert_true(is_sorted(gValues, N));

    for (int i = 0; i < N; i++) {
        gValues[i] = i;
    }
    qsort(gValues, N, sizeof(int), cmp_int);
    assert_true(is_sorted(gValues, N));

    for (int i = 0; i < N; i++) {
        gValues[i] = N - i;
    }
    qsort(gValues, N, sizeof(int), cmp_int);
    assert_true(is_sorted(gValues, N));
    assert_int_eq(1, gValues[0]);

    for (int i = 0; i < N; i++) {
        gValues[i] = 7;
    }
    qsort(gValues, N, sizeof(int), cmp_int);
    assert_true(is_sorted(gValues, N));


    // Small arrays (insertion sort) and an element size of 3
    static rec3_t recs[5] = {{'d'}, {'a'}, {'e'}, {'c'}, {'b'}};
    qsort(recs, 5, sizeof(rec3_t), cmp_rec3);
    for (int i = 0; i < 5; i++) {
        assert_int_eq('a' + i, recs[i].key);
    }
    qsort(gValues, 0, sizeof(int), cmp_int);
    qsort(gValues, 1, sizeof(int), cmp_int);


    // bsearch() on the sorted array 0 ... N - 1
    for (int i = 0; i < N; i++) {
        gValues[i] = 2 * i;
    }
    int key = 2 * 1234;
    assert_ptr_eq(&gValues[1234], bsearch(&key, gValues, N, sizeof(int), cmp_int));
    key = 0;
    assert_ptr_eq(&gValues[0], bsearch(&key, gValues, N, sizeof(int), cmp_int));
    key = 2 * (N - 1);
    assert_ptr_eq(&gValues[N - 1], bsearch(&key, gValues, N, sizeof(int), cmp_int));
    key = 3;
    assert_null(bsearch(&key, gValues, N, sizeof(int), cmp_int));
    key = -1;
    assert_null(bsearch(&key, gValues, N, sizeof(int), cmp_int));
    assert_null(bsearch(&key, gValues, 0, sizeof(int), cmp_int));
    #endif
}
