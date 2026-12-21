//
//  synch_tests.c
//  C Tests
//
//  Created by Dietmar Planitzer on 12/20/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <errno.h>
#include <ext/nanotime.h>
#include <serena/cnd.h>
#include <serena/mtx.h>
#include <serena/sem.h>
#include "asserts.h"

// The mtx, cnd and sem functions return 0 on success and an error number on
// failure. These tests check that the correct error number is returned. See the
// "mtx" and "sem" tests for tests with multiple vcpus.


static void test_mtx_errors(const nanotime_t* _Nonnull timeout)
{
    mtx_t m;

    assert_int_eq(EINVAL, mtx_init(&m, 0x7fff));


    // Not a timed mutex
    assert_int_eq(0, mtx_init(&m, mtx_plain));
    assert_int_eq(EINVAL, mtx_timedlock(&m, 0, timeout));

    assert_int_eq(0, mtx_trylock(&m));
    assert_int_eq(EBUSY, mtx_trylock(&m));
    assert_int_eq(0, mtx_unlock(&m));
    mtx_destroy(&m);


    assert_int_eq(0, mtx_init(&m, mtx_timed));
    assert_int_eq(0, mtx_timedlock(&m, 0, timeout));
    assert_int_eq(ETIMEDOUT, mtx_timedlock(&m, 0, timeout));

    // The timeout must not have released the mutex
    assert_int_eq(EBUSY, mtx_trylock(&m));
    assert_int_eq(0, mtx_unlock(&m));
    assert_int_eq(0, mtx_lock(&m));
    assert_int_eq(0, mtx_unlock(&m));
    mtx_destroy(&m);
}

static void test_cnd_errors(const nanotime_t* _Nonnull timeout)
{
    mtx_t m;
    cnd_t c;

    assert_int_eq(0, mtx_init(&m, mtx_plain));
    assert_int_eq(0, cnd_init(&c));

    assert_int_eq(0, mtx_lock(&m));
    assert_int_eq(ETIMEDOUT, cnd_timedwait(&c, &m, 0, timeout));

    // We must hold the mutex again after the timeout
    assert_int_eq(EBUSY, mtx_trylock(&m));
    assert_int_eq(0, mtx_unlock(&m));

    // Nobody is waiting
    assert_int_eq(0, cnd_signal(&c));
    assert_int_eq(0, cnd_broadcast(&c));

    cnd_destroy(&c);
    mtx_destroy(&m);
}

static void test_sem_errors(const nanotime_t* _Nonnull timeout)
{
    sem_t s;

    assert_int_eq(0, sem_init(&s, 1));
    assert_int_eq(0, sem_trywait(&s));
    assert_int_eq(EAGAIN, sem_trywait(&s));
    assert_int_eq(ETIMEDOUT, sem_timedwait(&s, 0, timeout));

    assert_int_eq(0, sem_post(&s));
    assert_int_eq(0, sem_timedwait(&s, 0, timeout));
    assert_int_eq(0, sem_post(&s));
    assert_int_eq(0, sem_wait(&s));
    sem_destroy(&s);
}

void synch_test(int argc, char *argv[])
{
    nanotime_t timeout;

    nanotime_from_ms(&timeout, 50);

    test_mtx_errors(&timeout);
    test_cnd_errors(&timeout);
    test_sem_errors(&timeout);
}
