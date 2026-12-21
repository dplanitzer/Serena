// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <serena/_syscall.h>
#include "asserts.h"


void kern_test(int argc, char *argv[])
{
    assert_int_eq(0, _syscall(SC_nullsys));
}
