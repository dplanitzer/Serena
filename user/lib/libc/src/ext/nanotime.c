//
//  ext/nanotime.c
//  libc, libsc
//
//  Created by Dietmar Planitzer on 2/12/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#include <ext/nanotime.h>
#include <limits.h>


const nanotime_t   NANOTIME_ZERO = {0l, 0l};
const nanotime_t   NANOTIME_INF = {LONG_MAX, NSEC_PER_SEC-1l};


void nanotime_from_ms(nanotime_t* _Nonnull ts, mseconds_t millis)
{
    if (millis <= 0) {
        *ts = NANOTIME_ZERO;
        return;
    }

    ts->tv_sec = millis / MSEC_PER_SEC;
    ts->tv_nsec = (millis % MSEC_PER_SEC) * 1000000l;
}

void nanotime_from_us(nanotime_t* _Nonnull ts, useconds_t micros)
{
    if (micros <= 0) {
        *ts = NANOTIME_ZERO;
        return;
    }

    ts->tv_sec = micros / USEC_PER_SEC;
    ts->tv_nsec = (micros % USEC_PER_SEC) * 1000l;
}


// The overflow checks come before the arithmetic because signed overflow is
// undefined.
mseconds_t nanotime_ms(const nanotime_t* _Nonnull ts)
{
    const long ms = ts->tv_nsec / 1000000l;

    if (ts->tv_sec > (LONG_MAX - ms) / MSEC_PER_SEC) {
        return LONG_MAX;
    }
    return ts->tv_sec * MSEC_PER_SEC + ms;
}

useconds_t nanotime_us(const nanotime_t* _Nonnull ts)
{
    const long us = ts->tv_nsec / 1000l;

    if (ts->tv_sec > (LONG_MAX - us) / USEC_PER_SEC) {
        return LONG_MAX;
    }
    return ts->tv_sec * USEC_PER_SEC + us;
}

int64_t nanotime_ns(const nanotime_t* _Nonnull ts)
{
    return (int64_t)ts->tv_sec * (int64_t)NSEC_PER_SEC + (int64_t)ts->tv_nsec;
}


void nanotime_add(nanotime_t* _Nonnull ts, const nanotime_t* _Nonnull t0, const nanotime_t* _Nonnull t1)
{
    // Both inputs are normalized. So the nanoseconds sum is < 2 * NSEC_PER_SEC
    // which fits into a 32 bit long
    long nsec = t0->tv_nsec + t1->tv_nsec;
    time_t carry = 0;

    if (nsec >= NSEC_PER_SEC) {
        nsec -= NSEC_PER_SEC;
        carry = 1;
    }

    // Saturate instead of overflowing. The check comes before the addition
    // because signed overflow is undefined
    if (t0->tv_sec > LONG_MAX - t1->tv_sec - carry) {
        *ts = NANOTIME_INF;
        return;
    }

    // 'ts' may be 't0' or 't1': all inputs have been read at this point
    ts->tv_sec = t0->tv_sec + t1->tv_sec + carry;
    ts->tv_nsec = nsec;
}

void nanotime_sub(nanotime_t* _Nonnull ts, const nanotime_t* _Nonnull t0, const nanotime_t* _Nonnull t1)
{
    ts->tv_sec = t0->tv_sec - t1->tv_sec;
    ts->tv_nsec = t0->tv_nsec - t1->tv_nsec;
    
    if (ts->tv_nsec < 0) {
        ts->tv_sec--;
        ts->tv_nsec += NSEC_PER_SEC;
    }

    // Check for underflow
    if (ts->tv_sec < 0) {
        *ts = NANOTIME_ZERO;
    }
}


void nanotime_normalize(nanotime_t* _Nonnull ts)
{
    if (ts->tv_sec < 0 || (ts->tv_sec == 0 && ts->tv_nsec < 0)) {
        // Input represents an underflow
        *ts = NANOTIME_ZERO;
        return;
    }


    // Move the whole seconds from the nanoseconds to the seconds. The division
    // truncates toward zero, so a negative remainder is moved into the range
    // [0..NSEC_PER_SEC) by borrowing one more second
    time_t carry = ts->tv_nsec / NSEC_PER_SEC;
    long nsec = ts->tv_nsec % NSEC_PER_SEC;

    if (nsec < 0) {
        nsec += NSEC_PER_SEC;
        carry--;
    }

    // tv_sec is >= 0 here. So only a positive carry can overflow. The check
    // comes before the addition because signed overflow is undefined
    if (carry > 0 && ts->tv_sec > LONG_MAX - carry) {
        *ts = NANOTIME_INF;
        return;
    }

    const time_t sec = ts->tv_sec + carry;
    if (sec < 0) {
        // The borrow underflowed
        *ts = NANOTIME_ZERO;
        return;
    }

    ts->tv_sec = sec;
    ts->tv_nsec = nsec;
}
