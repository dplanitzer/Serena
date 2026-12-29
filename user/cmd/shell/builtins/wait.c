// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#include "Args.h"
#include "Foreground.h"
#include "Utilities.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ext/nanotime.h>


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


typedef struct args {
    const char* duration;
} args_t;

static ARG_DECL(params,
    ARG_VERSION("1.0"),
    ARG_USAGE("wait <duration>[h,m,s,ms]"),

    ARG_REQUIRED_POSITIONAL_STRING(duration, "expected a time duration value")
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

int cmd_wait(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};
    const char* unit;

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;
    }

    const long ms = parse_time(args.duration, &unit);

    if (ms > 0l) {
        nanotime_t dur;

        nanotime_from_ms(&dur, ms);
        Foreground_Sleep(&dur);
    }
    else if (ms == kParse_BadUnit) {
        command_error(f->name, "unknown time unit '%s'", unit);
        f->status = EXIT_FAILURE;
    }
    else if (ms == kParse_BadValue) {
        command_error(f->name, "invalid duration '%s'", args.duration);
        f->status = EXIT_FAILURE;
    }

    return 0;
}
