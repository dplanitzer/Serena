//
//  __freg_file.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"


void __freg_file(FILE* _Nonnull s)
{
    __open_files_lock();

    deque_node_t* it = __gOpenFiles.first;
    while (it && it != &s->qe) {
        it = it->next;
    }
    if (it == NULL) {
        deque_add_last(&__gOpenFiles, &s->qe);
    }

    __open_files_unlock();
}
