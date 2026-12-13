//
//  _time.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 2/5/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef __KPI_TIME_H
#define __KPI_TIME_H 1

// Only the types that <time.h> needs. See <kpi/_nanotime.h> for the Serena
// specific time types.

// Big enough to hold a time value of up to a bit more than 49.5 days on LP32 systems
typedef unsigned long   clock_t;

// Seconds since 00:00, Jan 1st 1970 UTC
typedef long time_t;

#endif /* __KPI_TIME_H */
