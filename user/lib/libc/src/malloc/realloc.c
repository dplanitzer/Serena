//
//  realloc.c
//  libc
//
//  Created by Dietmar Planitzer on 8/24/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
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
