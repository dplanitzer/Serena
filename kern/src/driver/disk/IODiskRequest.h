// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef IODiskRequest_h
#define IODiskRequest_h

#include <ext/queue.h>
#include <kern/errno.h>
#include <kobj/AnyRefs.h>
#include <kpi/types.h>


#define IOV_MAX 128

typedef struct iovec {
    void* _Nonnull  iov_base;       // <- byte buffer to read or write 
    ssize_t         iov_len;        // <- request size in terms of bytes
} iovec_t;


// Invoked when a disk request has completed. The first 'rlen' bytes were
// transferred successfully. 'err' is the error that stopped the transfer early
// or EOK. Note that 'rlen' may be > 0 even if 'err' is not EOK.
typedef void (*IODiskCompletionFunc)(void* _Nullable ctx, void* _Nullable arg, errno_t err, ssize_t rlen);

typedef struct IODiskCompletion {
    IODiskCompletionFunc _Nonnull   f;
    void* _Nullable                 ctx;
    void* _Nullable                 arg;
} IODiskCompletion;


enum {
    kIODiskRequest_Read = 1,
    kIODiskRequest_Write,
    kIODiskRequest_FormatDisk,
    kIODiskRequest_FormatTrack,
    kIODiskRequest_SenseDisk,
};


// A request to a disk. The request is owned by the client and submitting it never
// copies it. These are the rules:
// - the client must keep the request, the I/O vectors and the buffers alive and
//   must not change them until the completion is called
// - the completion is never called if the submission returns an error. Otherwise
//   it is called exactly once
// - the completion is never called on the stack of the submitter. However, it may
//   be called before the submission has returned
// - the completion must be short. It is called without holding any lock and it
//   may submit new requests
// - the driver and the device must not access the request anymore once they have
//   called the completion. The client may already have reused or freed it
// - there is no guaranteed order between requests that are in flight at the same
//   time. A client that needs an order must wait for the first request before it
//   submits the second one
typedef struct IODiskRequest {
    // Set by the client
    int                         type;           // <- request type
    int                         iovcnt;         // <- number of I/O vectors (read, write)
    const iovec_t* _Nullable    iov;            // <- I/O vectors (read, write)
    off_t                       offset;         // <- position on the disk in terms of bytes (read, write, format track)
    IODiskCompletion            completion;     // <- called when the request is done
    char                        fillByte;       // <- data for all formatted sectors (format disk, format track)

    // Set by IODiskDriver
    void (* _Nonnull            done)(struct IODiskRequest* _Nonnull self);     // called by the device when the request is done
    IODiskDriverRef _Nonnull    driver;
    sno_t                       firstSector;
    scnt_t                      sectorCount;    // the I/O vectors describe exactly this many sectors

    // Used by the device while it owns the request
    queue_node_t                qe;

    // Set by the device
    errno_t                     err;            // -> error that stopped the transfer or EOK
    ssize_t                     rlen;           // -> number of bytes that were transferred successfully
} IODiskRequest;


// Must be called by a disk device when it is done with a request. The device must
// not access the request anymore after this.
#define IODiskRequest_Complete(__self, __err, __rlen) \
do { \
(__self)->err = (__err); \
(__self)->rlen = (__rlen); \
(__self)->done(__self); \
} while (0)

#endif /* IODiskRequest_h */
