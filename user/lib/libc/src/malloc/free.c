// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdlib.h>
#include "__malloc.h"


void free(void * _Nullable ptr)
{
    __malloc_lock();
    __lsta_dealloc(__gMainAllocator, ptr);
    __malloc_unlock();
}
