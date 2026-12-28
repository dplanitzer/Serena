// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "VM.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


int cmd_history(VM* _Nonnull vm, Frame* _Nonnull f)
{
    int count = VM_GetHistoryCount(vm);

    // We don't want to print the 'history' command if it is on top of the history
    // stack because this means that the user has just entered it to get the history.
    if (count > 0 && !strncmp(VM_GetHistoryAt(vm, count - 1), "history", 7)) {
        count--;
    }

    for (int i = count - 1; i >= 0; i--) {
        puts(VM_GetHistoryAt(vm, i));
    }

    // XXX should push an Array<String> 
    f->status = EXIT_SUCCESS;
    return 0;
}
