// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ext/nanotime.h>
#include <serena/process.h>
#include <serena/signal.h>
#include "asserts.h"


////////////////////////////////////////////////////////////////////////////////
// sig_send_no_perm_test

void sig_send_no_perm_test(int argc, char *argv[])
{
    proc_ids_info_t info;

    proc_info(PROC_SELF, PROC_INFO_IDS, &info);

    puts("Sending SIG_FORCE_QUIT to kerneld pid");
    assert_nok(EPERM, sig_send(SIG_TARGET_PROC, PID_KERNELD, SIG_FORCE_QUIT));

    puts("Sending SIG_FORCE_QUIT to kerneld process group");
    assert_nok(EPERM, sig_send(SIG_TARGET_PROC_GROUP, PID_KERNELD, SIG_FORCE_QUIT));

    puts("Sending SIG_FORCE_QUIT to kerneld session");
    assert_nok(EPERM, sig_send(SIG_TARGET_SESSION, PID_KERNELD, SIG_FORCE_QUIT));

    puts("Exiting");
    exit(0);
}


////////////////////////////////////////////////////////////////////////////////
// sig_wait_test

// sig_wait() returns all pending signals in the set at once
void sig_wait_test(int argc, char *argv[])
{
    const sigset_t set = sig_bit(SIG_USER_1) | sig_bit(SIG_USER_16) | sig_bit(SIG_USER_3);
    sigset_t sigs;

    // Nothing is pending
    errno = 0;
    assert_int_eq(-1, sig_wait(set, 0, &NANOTIME_ZERO, &sigs));
    assert_int_eq(ETIMEDOUT, errno);


    assert_ok(sig_send(SIG_TARGET_VCPU, 0, SIG_USER_1));
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, SIG_USER_2));
    assert_ok(sig_send(SIG_TARGET_VCPU, 0, SIG_USER_16));
    assert_ok(sig_wait(set, 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(SIG_USER_1) | sig_bit(SIG_USER_16), sigs);
    errno = 0;
    assert_int_eq(-1, sig_wait(set, 0, &NANOTIME_ZERO, &sigs));
    assert_int_eq(ETIMEDOUT, errno);


    // The signal that isn't in the set is still pending
    assert_ok(sig_pending(&sigs));
    assert_ulong_eq(sig_bit(SIG_USER_2), sigs);
    assert_ok(sig_wait(sig_bit(SIG_USER_2), 0, NULL, &sigs));
    assert_ulong_eq(sig_bit(SIG_USER_2), sigs);


    // Signals that are reserved for the kernel
    errno = 0;
    assert_int_eq(-1, sig_wait(sig_bit(SIG_URGENT), 0, &NANOTIME_ZERO, &sigs));
    assert_int_eq(EINVAL, errno);
}
