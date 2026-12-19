//
//  kpi/pipe.h
//  kpi
//
//  Created by Dietmar Planitzer on 5/13/25.
//  Copyright © 2025 Dietmar Planitzer. All rights reserved.
//

#ifndef _KPI_PIPE_H
#define _KPI_PIPE_H 1

#include <_cmndef.h>

__CPP_BEGIN

#define PIPE_FD_READ    0
#define PIPE_FD_WRITE   1

// Writes of at most PIPE_BUF bytes to a pipe are atomic: their data is not
// interleaved with data from other writers.
#define PIPE_BUF        512

__CPP_END

#endif /* _KPI_PIPE_H */
