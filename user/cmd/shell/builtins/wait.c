//
//  wait.c
//  sh
//
//  Created by Dietmar Planitzer on 4/22/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#include "Interpreter.h"
#include <clap.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>
#include <serena/clock.h>


typedef struct tim_conv {
    const char*     unit;
    time_t          unitToMillis;
} tim_conv_t;

static const tim_conv_t gConvTable[] = {
    {"ms", 1l},
    {"s", 1000l},
    {"m", 60l * 1000l},
    {"h", 60l * 60l * 1000l},
    {"", -1l}
};


static const char* ms_str = "";

static CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("wait <duration>[h,m,s,ms]"),

    CLAP_REQUIRED_POSITIONAL_STRING(&ms_str, "expected a time duration value")
);


// Parses a duration of the form <digits>[unit] and returns it in milliseconds.
// 'pOutUnit' receives a pointer to the unit portion of the string. Returns
// kParse_BadUnit if the unit is unknown and kParse_BadValue if the value is not
// a valid duration.
#define kParse_BadValue -1l
#define kParse_BadUnit  -2l

static long parse_time(const char* _Nonnull str, const char* _Nonnull * _Nonnull pOutUnit)
{
    char* ep;
    long mult = -1l;

    *pOutUnit = str;
    if (!isdigit((unsigned char)*str)) {
        return kParse_BadValue;
    }

    errno = 0;
    const long t = strtol(str, &ep, 10);
    if (errno == ERANGE) {
        return kParse_BadValue;
    }
    *pOutUnit = ep;

    if (*ep == '\0') {
        // Seconds by default
        mult = 1000l;
    }
    else {
        const tim_conv_t* cp = gConvTable;

        while (cp->unitToMillis > 0) {
            if (!strcmp(ep, cp->unit)) {
                mult = cp->unitToMillis;
                break;
            }

            cp++;
        }
    }

    if (mult < 0l) {
        return kParse_BadUnit;
    }
    if (t > LONG_MAX / mult) {
        return kParse_BadValue;
    }

    return t * mult;
}

int cmd_wait(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp)
{
    ms_str = "";

    const int status = clap_parse(clap_option_no_exit, params, argc, argv);
    int r = EXIT_SUCCESS;

    if (!clap_should_exit(status)) {
        const char* unit;
        const long ms = parse_time(ms_str, &unit);

        if (ms > 0l) {
            nanotime_t dur;

            nanotime_from_ms(&dur, ms);
            clock_sleep(CLOCK_MONOTONIC, 0, &dur);
        }
        else if (ms == kParse_BadUnit) {
            clap_error(argv[0], "unknown time unit '%s'", unit);
            r = EXIT_FAILURE;
        }
        else if (ms == kParse_BadValue) {
            clap_error(argv[0], "invalid duration '%s'", ms_str);
            r = EXIT_FAILURE;
        }
    }
    else {
        r = clap_exit_code(status);
    }

    OpStack_PushVoid(ip->opStack);
    return r;
}
