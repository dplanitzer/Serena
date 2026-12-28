// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "VM.h"
#include "Utilities.h"
#include <clap.h>
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#include <ext/stdio.h>
#include <serena/clock.h>


static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("uptime")
);


int cmd_uptime(VM* _Nonnull vm, Frame* _Nonnull f)
{
    char** argv;
    const int argc = Frame_GetArgv(f, &argv);

    nanotime_t ti;
    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int r;

    if (clap_should_exit(status)) {
        r = clap_exit_code(status);
    }
    else if (clock_time(CLOCK_MONOTONIC, &ti) == 0) {
        const time_t h = ti.tv_sec / 3600;
        const time_t minsAsSecs = ti.tv_sec - h * 3600;
        const time_t m = minsAsSecs / 60;
        const time_t s = minsAsSecs - m * 60;

        iprintf("Uptime: %.2ld:%.2ld:%.2ld\n", h, m, s);
        r = EXIT_SUCCESS;
    }
    else {
        print_error(argv[0], NULL, errno);
        r = EXIT_FAILURE;
    }

    f->status = r;
    return 0;
}
