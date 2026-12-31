// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef IODiskCommand_h
#define IODiskCommand_h

#include <ext/queue.h>
#include <kern/errno.h>
#include <kdispatch/kdispatch.h>
#include <driver/disk/IODiskRequest.h>


// Represents a disk request on the dispatch queue of a disk device
typedef struct IODiskCommand {
    union {
        struct kdispatch_item   item;
        queue_node_t            qe;
    }                                       u;
    IOSynchronousDiskDeviceRef _Nonnull     device;
    IODiskRequest* _Nonnull                 req;
} IODiskCommand;


// Returns an uninitialized command
extern errno_t IODiskCommand_Get(IODiskCommand* _Nullable * _Nonnull pOutCmd);
extern void IODiskCommand_Put(IODiskCommand* _Nullable cmd);

#endif /* IODiskCommand_h */
