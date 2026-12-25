// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <stdio.h>
#include <ext/atomic.h>
#include <ext/nanotime.h>
#include <ext/rc.h>
#include <serena/clock.h>
#include <serena/mtx.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"


void atomic_test(int argc, char *argv[])
{
    atomic_int val;

    atomic_init(&val, 0);

    assert_int_eq(0, atomic_int_fetch_add(&val, 1));
    assert_int_eq(1, atomic_int_fetch_add(&val, 1));

    assert_int_eq(2, atomic_int_fetch_sub(&val, 1));
    assert_int_eq(1, atomic_int_fetch_sub(&val, 1));
    assert_int_eq(0, atomic_int_load(&val));

    assert_int_eq(0, atomic_int_exchange(&val, 5));
    assert_int_eq(5, atomic_int_fetch_or(&val, 0x12));
    assert_int_eq(0x17, atomic_int_fetch_and(&val, 0x13));
    assert_int_eq(0x13, atomic_int_fetch_xor(&val, 0x30));
    assert_int_eq(0x23, atomic_int_load(&val));

    int expected = 1;
    assert_bool_eq(false, atomic_int_compare_exchange_strong(&val, &expected, 7));
    assert_int_eq(0x23, expected);
    assert_int_eq(0x23, atomic_int_load(&val));
    assert_bool_eq(true, atomic_int_compare_exchange_strong(&val, &expected, 7));
    assert_int_eq(0x23, expected);
    assert_int_eq(7, atomic_int_load(&val));
}


////////////////////////////////////////////////////////////////////////////////
// atomic_mt_test

#define MT_WORKERS  4
#define MT_SECONDS  20

static atomic_int       gStop;
static atomic_int       gRunning;
static atomic_int       gAdd;
static atomic_int       gSub;
static atomic_int       gCas;
static atomic_int       gBits;
static atomic_int       gXor;
static atomic_int       gToken;
static ref_count_t      gRc;
static mtx_t            gMtx;
static volatile int     gMtxCount;
static int              gLoops[MT_WORKERS];
static int              gTokens[MT_WORKERS];

static void atomic_mt_worker(void* _Nullable arg)
{
    const int id = (int)arg;
    const int bit = 1 << id;
    int token = id + 1;
    int loops = 0;

    while (atomic_int_load(&gStop) == 0) {
        atomic_int_fetch_add(&gAdd, 1);
        atomic_int_fetch_sub(&gSub, 1);

        int old = atomic_int_load(&gCas);
        while (!atomic_int_compare_exchange_strong(&gCas, &old, old + 1)) {
        }

        // Nobody else changes our bit
        assert_int_eq(0, atomic_int_fetch_or(&gBits, bit) & bit);
        assert_int_eq(bit, atomic_int_fetch_and(&gBits, ~bit) & bit);
        atomic_int_fetch_xor(&gXor, bit);

        // Tokens change hands but they never get lost
        token = atomic_int_exchange(&gToken, token);

        rc_retain(&gRc);
        assert_bool_eq(false, rc_release(&gRc));

        mtx_lock(&gMtx);
        gMtxCount = gMtxCount + 1;
        mtx_unlock(&gMtx);

        loops++;
    }

    gLoops[id] = loops;
    gTokens[id] = token;
    atomic_int_fetch_sub(&gRunning, 1);
}

// Several vcpus change the same variables all the time. An update gets lost if an
// atomic operation isn't really atomic.
void atomic_mt_test(int argc, char *argv[])
{
    vcpu_attr_t attr;
    nanotime_t dly;
    int loops = 0, tokens = 0, bits = 0;

    atomic_init(&gStop, 0);
    atomic_init(&gRunning, MT_WORKERS);
    atomic_init(&gAdd, 0);
    atomic_init(&gSub, 0);
    atomic_init(&gCas, 0);
    atomic_init(&gBits, 0);
    atomic_init(&gXor, 0);
    atomic_init(&gToken, 0);
    gRc = RC_INIT;
    assert_int_eq(0, mtx_init(&gMtx, mtx_plain));

    vcpu_attr_init(&attr);
    vcpu_attr_setqos(&attr, VCPU_QOS_INTERACTIVE, VCPU_PRI_NORMAL);
    for (int i = 0; i < MT_WORKERS; i++) {
        assert_not_null(vcpu_acquire(atomic_mt_worker, (void*)i, &attr));
    }
    vcpu_attr_destroy(&attr);

    printf("Running for %d seconds...\n", MT_SECONDS);
    nanotime_from_sec(&dly, MT_SECONDS);
    assert_int_eq(0, clock_sleep(CLOCK_MONOTONIC, 0, &dly));

    atomic_int_store(&gStop, 1);
    nanotime_from_ms(&dly, 100);
    while (atomic_int_load(&gRunning) > 0) {
        clock_sleep(CLOCK_MONOTONIC, 0, &dly);
    }

    for (int i = 0; i < MT_WORKERS; i++) {
        printf("vcpu %d: %d loops\n", i, gLoops[i]);
        loops += gLoops[i];
        tokens += gTokens[i];
        bits |= (gLoops[i] & 1) << i;
    }

    assert_int_eq(loops, atomic_int_load(&gAdd));
    assert_int_eq(-loops, atomic_int_load(&gSub));
    assert_int_eq(loops, atomic_int_load(&gCas));
    assert_int_eq(0, atomic_int_load(&gBits));
    assert_int_eq(bits, atomic_int_load(&gXor));
    assert_int_eq(1 + 2 + 3 + 4, tokens + atomic_int_load(&gToken));
    assert_int_eq(1, rc_getcount(&gRc));
    assert_int_eq(loops, gMtxCount);
}
