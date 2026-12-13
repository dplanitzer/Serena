//
//  __fdreg_file.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


bool __fdreg_file(FILE* _Nonnull s)
{
    __open_files_lock();

    // Only compare node pointers. 's' may point to a stream that was closed
    // and freed already
    deque_node_t* it = __gOpenFiles.first;
    while (it && it != &s->qe) {
        it = it->next;
    }
    if (it) {
        deque_remove(&__gOpenFiles, it);
    }

    __open_files_unlock();

    return (it != NULL) ? true : false;
}
