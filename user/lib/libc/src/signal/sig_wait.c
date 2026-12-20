//
//  sig_wait.c
//  libc
//
//  Created by Dietmar Planitzer on 7/6/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include <serena/_syscall.h>
#include <serena/signal.h>

int sig_wait(const sigset_t* _Nonnull set, int flags, const nanotime_t* _Nullable wtp, int* _Nonnull signo)
{
    return (int)_syscall(SC_sig_wait, set, flags, wtp, signo);
}
