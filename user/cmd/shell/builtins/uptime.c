// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Utilities.h"
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#include <ext/stdio.h>
#include <serena/clock.h>


static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("uptime")
);


int cmd_uptime(VM* _Nonnull vm, Frame* _Nonnull f)
{
    nanotime_t ti;

    if (!Frame_ParseArgs(vm, f, params, NULL)) {
        return 0;
    }

    if (clock_time(CLOCK_MONOTONIC, &ti) == 0) {
        const time_t h = ti.tv_sec / 3600;
        const time_t minsAsSecs = ti.tv_sec - h * 3600;
        const time_t m = minsAsSecs / 60;
        const time_t s = minsAsSecs - m * 60;

        fiprintf(vm->out, "Uptime: %.2ld:%.2ld:%.2ld\n", h, m, s);
    }
    else {
        print_error(f->name, NULL, errno);
        f->status = EXIT_FAILURE;
    }

    return 0;
}
