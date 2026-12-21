// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdlib.h>
#include "__malloc.h"


void * _Nullable malloc(size_t size)
{
    __malloc_lock();
    void* ptr = __lsta_alloc(__gMainAllocator, size);
    
    if (ptr == NULL) {
        __malloc_nomem();
    }
    __malloc_unlock();

    return ptr;
}
