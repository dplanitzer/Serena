// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include <stdio.h>
#include <string.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("history")
);


int cmd_history(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (!Frame_ParseArgs(vm, f, params, NULL)) {
        return 0;
    }

    int count = VM_GetHistoryCount(vm);

    // We don't want to print the 'history' command if it is on top of the history
    // stack because this means that the user has just entered it to get the history.
    if (count > 0 && !strncmp(VM_GetHistoryAt(vm, count - 1), "history", 7)) {
        count--;
    }

    for (int i = count - 1; i >= 0; i--) {
        fputs(VM_GetHistoryAt(vm, i), vm->out);
        fputc('\n', vm->out);
    }

    // XXX should push an Array<String> 
    return 0;
}
