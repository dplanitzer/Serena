// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include <dispatch.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ext/math.h>
#include <ext/nanotime.h>
#include <serena/clock.h>
#include <serena/mtx.h>
#include <serena/vcpu.h>
#include <serena/vcpu_acquire.h>
#include "asserts.h"


#define NUM_WORKERS     16
#define NUM_VPS         4
#define NUM_PATTERNS    8

static const char* gAvailablePattern[NUM_PATTERNS] = {
    "Hello World Out There Or So",
    "The quick brown fox jumped over something",
    "Tomorrow isn't Today and neither Yesterday",
    "The purpose of a Kernel is to do stuff",
    "which is different from userspace, because",
    "the apps over there do stuff in a different way",
    "Rockets are faster than cars I think, though not quite sure",
    "About that and whether ships aren't the fastest of them all!",
};

static dispatch_t gDispatcher;
static mtx_t gMutex;
static int gCurrentPatternIndex;
static char gCurrentPattern[256];


static void select_and_write_pattern(void)
{
    gCurrentPatternIndex = (gCurrentPatternIndex + 1) % NUM_PATTERNS;

    char* dst = gCurrentPattern;
    const char* src = gAvailablePattern[gCurrentPatternIndex];
    size_t len = strlen(src) + 1;
    nanotime_t dl;
    
    nanotime_from_ms(&dl, 4);

    while (len > 0) {
        const size_t nBytesToCopy = __min(len, 4);

        memcpy(dst, src, nBytesToCopy);
        src += nBytesToCopy;
        dst += nBytesToCopy;
        len -= nBytesToCopy;

       //assert_ok(clock_sleep(CLOCK_MONOTONIC, 0, &dl));
    }

    printf("W: '%s'\n", gCurrentPattern);
}

static void OnWork(void* _Nonnull pValue)
{
    assert_ok(mtx_lock(&gMutex));
    printf("R: %d\n", gCurrentPatternIndex);

    // Make sure that we find the expected pattern in the pattern buffer
    assert_true(gCurrentPatternIndex >= 0 && gCurrentPatternIndex < NUM_PATTERNS);
    assert_int_eq(0, strcmp(gCurrentPattern, gAvailablePattern[gCurrentPatternIndex]));

    // Select a new pattern and write it to the pattern buffer
    select_and_write_pattern();

    assert_ok(mtx_unlock(&gMutex));

    assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnWork, NULL));
}


void mtx_test(int argc, char *argv[])
{
    dispatch_attr_t attr = DISPATCH_ATTR_INIT_FIXED_CONCURRENT_UTILITY(NUM_VPS);

    gDispatcher = dispatch_create(&attr);
    assert_not_null(gDispatcher);

    assert_ok(mtx_init(&gMutex, mtx_plain));
   // setvbuf(stdout, NULL, _IONBF, 0);
    
    gCurrentPatternIndex = 0;
    select_and_write_pattern();

    for (size_t i = 0; i < NUM_WORKERS; i++) {
        assert_ok(dispatch_async(gDispatcher, (dispatch_async_func_t)OnWork, NULL));
    }
}


////////////////////////////////////////////////////////////////////////////////
// mtx_exit_test

static mtx_t gExitMutex;

static void mtx_exit_waiter(void* _Nullable arg)
{
    (void)mtx_lock(&gExitMutex);
    // -> should not print
    puts("bad");
}

// Exits while another vcpu is blocked on a mutex that is never unlocked.
// -> should print 'ok' and the shell prompt should come back. The process never
//    finishes terminating if the exit fails to abort the blocked vcpu
void mtx_exit_test(int argc, char *argv[])
{
    vcpu_attr_t attr;
    nanotime_t dly;

    assert_ok(mtx_init(&gExitMutex, mtx_plain));
    assert_ok(mtx_lock(&gExitMutex));

    vcpu_attr_init(&attr);
    vcpu_attr_setqos(&attr, VCPU_QOS_INTERACTIVE, VCPU_PRI_NORMAL);
    assert_not_null(vcpu_acquire((vcpu_func_t)mtx_exit_waiter, NULL, &attr));

    // Give the vcpu time to block on the mutex
    nanotime_from_ms(&dly, 500);
    assert_ok(clock_sleep(CLOCK_MONOTONIC, 0, &dly));
}
