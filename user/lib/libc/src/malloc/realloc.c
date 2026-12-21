// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <stdlib.h>
#include "__malloc.h"


void * _Nullable realloc(void * _Nullable ptr, size_t new_size)
{
    __malloc_lock();
    void* np = __lsta_realloc(__gMainAllocator, ptr, new_size);

    if (np == NULL) {
        __malloc_nomem();
    }
    __malloc_unlock();
    
    return np;
}
