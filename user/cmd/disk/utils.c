// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "cmds.h"
#include <ext/stdlib.h>
#include <ext/stdio.h>
#include <string.h>


char* _Nonnull fmt_byte_size(uint64_t msize, char* _Nonnull buf)
{
#define N_UNITS 5
    static const char* postfix[N_UNITS] = { "", "K", "M", "G", "T" };
    uint64_t unit_size = msize;
    int i = 0;

    // Only switch from K to M (or M to G, etc) once there are at least 10 of the bigger
    // unit. Otherwise a 1760K floppy disk would be shown as 2M.
    for (;;) {
        const uint64_t limit = (i == 0) ? 1024ull : 10ull * 1024ull;

        if (unit_size < limit || i == N_UNITS - 1) {
            // Round up if needed. Because i.e. a little bit of RAM may be used 
            // by the firmware/boot services and we don't want to show 1MB when
            // there's really 2MB and firmware uses 16KB of it...
            const uint64_t tmp_size = unit_size << (i * 10);

            if (tmp_size < msize) {
                unit_size++;
            }
            
            ulltoa(unit_size, buf, 10);
            strcat(buf, postfix[i]);
            break;
        }

        unit_size >>= 10ull;
        i++;
    }

    return buf;
}


void print_table(const char* _Nonnull labels[], const char* _Nonnull values[], int count)
{
    for (int pass = 0; pass < 2; pass++) {
        const bool isLabels = (pass == 0);
        const char** strs = (isLabels) ? labels : values;

        for (int i = 0; i < count; i++) {
            const size_t llen = strlen(labels[i]);
            const size_t vlen = strlen(values[i]);
            const int width = (int)((llen > vlen) ? llen : vlen);
            const char* sep = (i < count - 1) ? "  " : "\n";

            if (isLabels) {
                // Labels are left aligned. No trailing padding after the last
                // column
                iprintf("%-*s%s", (i < count - 1) ? width : 0, strs[i], sep);
            }
            else {
                // Values are right aligned
                iprintf("%*s%s", width, strs[i], sep);
            }
        }
    }
}
