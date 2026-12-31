// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef DiskCache_h
#define DiskCache_h

#include <stdbool.h>
#include <kern/errno.h>
#include <ext/queue.h>
#include <kobj/AnyRefs.h>
#include <filesystem/FSBlock.h>
#include <kpi/disk.h>


// A session is allocated and owned by the disk cache. It is opaque to clients.
struct DiskSession;
typedef struct DiskSession* DiskSessionRef;


extern DiskCacheRef _Nonnull  gDiskCache;

extern errno_t DiskCache_Create(size_t blockSize, size_t maxBlockCount, DiskCacheRef _Nullable * _Nonnull pOutSelf);

// Returns the number of bytes that a single block in the disk cache can hold.
extern size_t DiskCache_GetBlockSize(DiskCacheRef _Nonnull self);


// Allocates and opens a new disk cache session. The session will be backed by the given disk
// and the session will automatically map a disk cache (logical) block to one or
// more disk sectors. If the logical block size is evenly divisible by the
// sector size then multiple sectors will be packed into a single logical block.
// If on the other hand the sector size is not a multiple of the logical block
// size (eg CD-ROM sector size: 2,352 bytes) then a single sector will be mapped
// to a single logical block. The remaining bytes will be ignored on write and
// filled with zeros on read.  
// Returns ENOTSUP if the sector size of the disk is not supported. This is the
// case if the sector size is 0 or bigger than the block size.
// A session is bound to the disk that 'info' describes. It is permanently lost once
// this disk has been removed from the drive or replaced with another one: cached
// blocks are discarded, including dirty ones, and all calls that access blocks
// return ENOMEDIUM or EDISKCHANGE. This is the case even if the same disk is
// inserted again since we can't tell whether it was modified in the meantime.
// A session becomes read-only if the disk turns out to be write-protected: dirty
// blocks are discarded and all calls that want to modify a block return EROFS.
// Any other write error leaves the block dirty. The write is retried by the next
// sync and the block is discarded if its space is needed for another block.
// The caller must free the session with DiskCache_DestroySession() once it is no
// longer needed.
extern errno_t DiskCache_OpenSession(DiskCacheRef _Nonnull self, IODiskDriverRef _Nonnull disk, const disk_info_t* _Nonnull info, DiskSessionRef _Nullable * _Nonnull pOutSession);

// Writes all dirty blocks to disk and closes the session. The session is closed
// in any case. It stays allocated: all calls on a closed session return ENODEV.
// Does nothing and returns EOK if the session is already closed. Returns EOK if all data that was written in this session has made
// it to the disk; otherwise the error of the first write whose data was lost.
extern errno_t DiskCache_CloseSession(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s);

// Frees the session. Closes it first if it is still open. The caller must ensure
// that no one else is using the session anymore.
extern void DiskCache_DestroySession(DiskCacheRef _Nonnull self, DiskSessionRef _Nullable s);

// Returns the number of blocks on the disk of the session.
extern blkcnt_t DiskCache_GetBlockCount(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s);

extern errno_t DiskCache_PrefetchBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba);
extern errno_t DiskCache_SyncBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba);

// Maps and unmaps a block. Mapping a block allows direct access to the content
// of the disk block.
extern errno_t DiskCache_MapBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba, MapBlock mode, FSBlock* _Nonnull blk);
extern errno_t DiskCache_UnmapBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, intptr_t token, WriteBlock mode);

// Pins and unpins the block (disk, media, lba). Pin a block to prevent it from
// being written to disk. A pinned block that is dirty will be retained in
// memory until it is unpinned and a sync of the block is triggered. 
extern errno_t DiskCache_PinBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba);
extern errno_t DiskCache_UnpinBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba);

// Writes all dirty blocks of the session to disk. Returns an error if some data could
// not be written, either now or earlier.
extern errno_t DiskCache_Sync(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s);

#endif /* DiskCache_h */
