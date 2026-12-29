// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Args.h"
#include <flowterm.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("cls"),
    ARG_PROLOG("Clear the screen.")
);


int cmd_cls(VM* _Nonnull vm, Frame* _Nonnull f)
{
    if (Frame_ParseArgs(vm, f, params, NULL)) {
        // There is nothing to clear if the output is captured or goes to a file
        if (ft_ctx_isterm(vm->term)) {
            ft_ctx_cls(vm->term);
            ft_ctx_flush(vm->term);
        }
    }

    return 0;
}
