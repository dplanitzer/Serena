// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#include "test_path.h"
#include <serena/process.h>


char gTestPath[PATH_MAX];


void init_test_path(void)
{
    if (proc_property(PROC_SELF, PROC_PROP_ABSPATH, gTestPath, sizeof(gTestPath)) != 0) {
        gTestPath[0] = '\0';
    }
}
