// SPDX-License-Identifier: MIT
//
// Copyright (c) 2027 Dietmar Planitzer
//

#ifndef TEST_PATH_H
#define TEST_PATH_H 1

#include <_cmndef.h>
#include <limits.h>

__CPP_BEGIN

// Absolute path of the test program. For tests that execute it a second time.
// It is an empty string if the path isn't known.
extern char gTestPath[PATH_MAX];

extern void init_test_path(void);

__CPP_END

#endif /* TEST_PATH_H */
