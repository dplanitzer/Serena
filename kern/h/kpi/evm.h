// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef _KPI_EVM_H
#define _KPI_EVM_H 1

#include <_cmndef.h>
#include <stddef.h>
#include <stdint.h>

__CPP_BEGIN

// Event source types
#define EVM_SRC_FD      1   /* 'id' is a descriptor */
#define EVM_SRC_PROC    2   /* 'id' is a process event */
#define EVM_SRC_CHILD   3   /* 'id' is the pid of an observed child process */
#define EVM_SRC_CUSTOM  4   /* Posted with evm_post(). Needs no registration */


// evm_cntl() operations
#define EVM_OP_ADD      1   /* Register the source and enable it */
#define EVM_OP_REMOVE   2   /* Remove the registration */
#define EVM_OP_ENABLE   3   /* Enable a one-shot source again after its event was delivered */


// evm_change flags
#define EVM_FLAG_ONESHOT    0x01    /* Disable the source when its event is delivered. It stays quiet until EVM_OP_ENABLE */


// Biggest number of custom events that a monitor is able to queue up
#define EVM_POST_CAPACITY_MAX   1024


// A single change to the registrations of an event monitor. 'type' and 'id' name
// the source. All other fields are only used by EVM_OP_ADD.
typedef struct evm_change {
    int             op;
    int             type;
    int             id;
    unsigned int    flags;          // EVM_FLAG_XXX
    unsigned int    events;         // Descriptor: FD_EVT_XXX
    size_t          min_read;       // Pipe: report READABLE once this many bytes are readable. 0 means default (1)
    size_t          min_write;      // Pipe: report WRITABLE once this many bytes are writable. 0 means default (PIPE_BUF)
    void* _Nullable context;
} evm_change_t;


typedef struct evm_event {
    int             type;
    int             id;
    unsigned int    events;         // Descriptor: FD_EVT_XXX. Custom event: 0
    intptr_t        data[2];        // Descriptor: readable and writable byte count. Custom event: payload
    void* _Nullable context;        // From the registration. NULL for custom events
} evm_event_t;

__CPP_END

#endif /* _KPI_EVM_H */
