//
//  utils.h
//  status
//
//  Created by Dietmar Planitzer on 4/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#include <_cmndef.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <ext/nanotime.h>

// Large enough for any uint64_t value plus the unit postfix
#define FMT_MEM_SIZE_BUFFER_SIZE    24
#define FMT_DURATION_BUFFER_SIZE    9

extern char* _Nonnull fmt_mem_size(uint64_t msize, char* _Nonnull buf);
extern char* _Nonnull fmt_duration(const nanotime_t* _Nonnull dur, char* _Nonnull buf);
