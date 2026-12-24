// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef FSContainer_h
#define FSContainer_h

#include <kobj/Object.h>
#include <filesystem/FSBlock.h>
#include <kpi/disk.h>
#include <kpi/filesystem.h>


// A filesystem container provides access to the data on a mass storage device
// or a collection of distinct mass storage devices under the assumption that
// this data represents the persistent state of a filesystem.
open_class(FSContainer, Object,
    size_t      blockSize;          // byte size of a logical disk block. A single logical disk block may map to multiple physical blocks. The FSContainer transparently takes care of the mapping
    blkcnt_t    blockCount;         // overall number of addressable blocks in this FSContainer
    uint32_t    flags;              // FS flags defined by the FS container. FS_FLAG_READ_ONLY may be turned on later if the storage turns out to be write-protected
);
open_class_funcs(FSContainer, Object,

    // Invoked by the filesystem to disconnect it from the underlying storage.
    // This method guarantees that (1) it syncs all cached/pending data to the
    // underlying storage (synchronously) before returning and that (2) all
    // future map, prefetch, sync, etc requests will return with an ENODEV error
    // and never access the storage again. Additionally this method guarantees
    // that it will block the caller as long as an active mapping is still
    // outstanding (means that as long as there's a mapBlock() without a
    // matching unmapBlock() active, this method will wait for the unmapBlock()
    // to happen before it disconnects).
    // Returns EOK if all data has made it to the storage. Otherwise returns the
    // error of the first write whose data was lost, no matter when this happened.
    // The container is disconnected in any case.
    errno_t (*disconnect)(void* _Nonnull self);


    // Acquires the disk block with the block address 'lba'. The acquisition is
    // done according to the acquisition mode 'mode'. An error is returned if
    // the disk block needed to be loaded and loading failed for some reason.
    // Once done with the block, it must be relinquished by calling the
    // relinquishBlock() method.
    errno_t (*mapBlock)(void* _Nonnull self, blkno_t lba, MapBlock mode, FSBlock* _Nonnull blk);

    // Unmaps the disk block 'pBlock' and writes the disk block back to
    // disk according to the write back mode 'mode'.
    errno_t (*unmapBlock)(void* _Nonnull self, intptr_t token, WriteBlock mode);

    // Prefetches a block and stores it in the disk cache if possible. The prefetch
    // is executed asynchronously. An error is returned if the prefetch could not
    // be successfully started. Note that the returned error does not indicate
    // whether the read operation as such was successful or not.
    errno_t (*prefetchBlock)(void* _Nonnull self, blkno_t lba);


    // Synchronously flushes the block at the logical block address 'lba' to
    // disk if it contains unwritten (dirty) data. Does nothing if the block is
    // clean.
    errno_t (*syncBlock)(void* _Nonnull self, blkno_t lba);

    // Synchronously flushes all cached and unwritten blocks belonging to this
    // FS container to disk(s).
    errno_t (*sync)(void* _Nonnull self);


    // Returns information about the filesystem container and specified by
    // 'flavor', which is one of the FS_INFO_XXX constants.
    // Override: Optional
    // Default: Returns EINVAL
    errno_t (*getInfo)(void* _Nonnull self, int flavor, fs_info_ref _Nonnull pOutInfo);

    // Returns a copy of a container property specified by 'flavor', which is
    // one of the FS_PROP_XXX constants.
    // Override: Optional
    // Default: Returns EINVAL
    errno_t (*getProperty)(void* _Nonnull self, int flavor, char* _Nonnull buf, size_t bufSize);
);


//
// Methods for use by FSContainer users.
//

#define FSContainer_GetBlockCount(__self)\
((FSContainerRef)__self)->blockCount

#define FSContainer_GetBlockSize(__self)\
((FSContainerRef)__self)->blockSize

#define FSContainer_GetFlags(__self)\
((FSContainerRef)__self)->flags

#define FSContainer_IsReadOnly(__self)\
((((FSContainerRef)__self)->flags & FS_FLAG_READ_ONLY) == FS_FLAG_READ_ONLY ? true : false)


#define FSContainer_Disconnect(__self) \
invoke_0(disconnect, FSContainer, __self)


#define FSContainer_MapBlock(__self, __lba, __mode, __blk) \
invoke_n(mapBlock, FSContainer, __self, __lba, __mode, __blk)

#define FSContainer_UnmapBlock(__self, __token, __mode) \
invoke_n(unmapBlock, FSContainer, __self, __token, __mode)

#define FSContainer_PrefetchBlock(__self, __lba) \
invoke_n(prefetchBlock, FSContainer, __self, __lba)


#define FSContainer_SyncBlock(__self, __lba) \
invoke_n(syncBlock, FSContainer, __self, __lba)

#define FSContainer_Sync(__self) \
invoke_0(sync, FSContainer, __self)


#define FSContainer_GetInfo(__self, __flavor, __info) \
invoke_n(getInfo, FSContainer, __self, __flavor, __info)

#define FSContainer_GetProperty(__self, __flavor, __buf, __bufSize) \
invoke_n(getProperty, FSContainer, __self, __flavor, __buf, __bufSize)


//
// Methods for use by FSContainer subclassers.
//

extern errno_t FSContainer_Create(Class* _Nonnull pClass, blkcnt_t blockCount, size_t blockSize, uint32_t flags, FSContainerRef _Nullable * _Nonnull pOutSelf);

#endif /* FSContainer_h */
