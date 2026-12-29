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
        ft_cls();
        ft_flush();
    }

    return 0;
}
