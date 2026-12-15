//
//  utils.c
//  status
//
//  Created by Dietmar Planitzer on 4/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include "utils.h"
#include <stdio.h>
#include <ext/stdlib.h>
#include <ext/string.h>


char* fmt_mem_size(uint64_t msize, char* _Nonnull buf)
{
#define N_UNITS 4
    static const char* postfix[N_UNITS] = { "", "K", "M", "G" };
    uint64_t unit_size = msize;
    int i = 0;

    for (;;) {
        if (unit_size < 1024ull || i == N_UNITS - 1) {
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

char* _Nonnull fmt_duration(const nanotime_t* _Nonnull dur, char* _Nonnull buf)
{
    // A negative duration (e.g. a process created after the current time was
    // sampled) is shown as 0
    time_t secs = (dur->tv_sec > 0) ? dur->tv_sec : 0;
    time_t hours = secs / 3600;
    secs -= hours * 3600;
    time_t mins = secs / 60;
    secs -= mins * 60;

    if (hours > 99) {
        hours = 99; //XXX for now
    }

    const div_t hd = div(hours, 10);
    const div_t md = div(mins, 10);
    const div_t sd = div(secs, 10);

    buf[0] = '0' + hd.quot;
    buf[1] = '0' + hd.rem;
    buf[2] = ':';
    buf[3] = '0' + md.quot;
    buf[4] = '0' + md.rem;
    buf[5] = ':';
    buf[6] = '0' + sd.quot;
    buf[7] = '0' + sd.rem;
    buf[8] = '\0';

    return buf;
}
