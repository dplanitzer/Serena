//
//  kpi/_sig_atomic.h
//  kpi
//
//  Created by Dietmar Planitzer on 12/14/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef __KPI_SIG_ATOMIC_H
#define __KPI_SIG_ATOMIC_H 1

// An integer type that can be accessed as an atomic entity even in the presence
// of asynchronous interrupts. Declare variables of this type 'volatile'.
typedef int sig_atomic_t;

#endif /* __KPI_SIG_ATOMIC_H */
