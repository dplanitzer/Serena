// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "DiskCachePriv.h"
#include <assert.h>
#include <limits.h>
#include <string.h>
#include <ext/bit.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
#include <sched/vcpu.h>


// Define to force all writes to be synchronous
//#define __FORCE_WRITES_SYNC 1


errno_t DiskCache_OpenSession(DiskCacheRef _Nonnull self, DiskDriverRef _Nonnull disk, const disk_info_t* _Nonnull info, DiskSessionRef _Nullable * _Nonnull pOutSession)
{
    decl_try_err();
    size_t s2bFactor, trailPadSize;
    blkcnt_t blocksPerCluster;
    DiskSessionRef s = NULL;
    DiskOp* dop = NULL;

    *pOutSession = NULL;


    // A block holds one or more whole sectors. A power-of-2 sector size must
    // not be bigger than the block size. A sector size that isn't a power of 2
    // is mapped to a single block and must be smaller than the block size. The
    // remaining bytes of the block are ignored.
    if (info->sectorSize == 0 || info->sectorSize > self->blockSize) {
        return ENOTSUP;
    }

    if (ispow2_sz(info->sectorSize)) {
        s2bFactor = self->blockSize / info->sectorSize;
        trailPadSize = 0;
    }
    else {
        s2bFactor = 1;
        trailPadSize = self->blockSize - info->sectorSize;
    }


    // The disk reads/writes 'sectorsPerRdwr' sectors in one go. Convert this to
    // the number of blocks per cluster read. Disable clustering if a cluster
    // doesn't consist of whole blocks. A cluster read can not use more iovecs
    // than the disk driver accepts.
    if (info->sectorsPerRdwr >= s2bFactor && (info->sectorsPerRdwr % s2bFactor) == 0) {
        blocksPerCluster = info->sectorsPerRdwr / s2bFactor;
    }
    else {
        blocksPerCluster = 1;
    }
    if (blocksPerCluster > IOV_MAX) {
        blocksPerCluster = IOV_MAX;
    }


    try(kalloc_cleared(sizeof(struct DiskSession), (void**)&s));
    try(DiskOp_Create(blocksPerCluster, self, &dop));


    mtx_lock(&self->interlock);

    s->disk = Object_Retain(disk);
    s->sessionId = self->nextAvailSessionId;
    s->diskId = info->diskId;
    s->blockCount = info->sectorsPerDisk / s2bFactor;
    s->sectorSize = info->sectorSize;
    s->s2bFactor = s2bFactor;
    s->trailPadSize = trailPadSize;
    s->blocksPerCluster = blocksPerCluster;
    s->activeMappingsCount = 0;
    s->dopsCache = QUEUE_INIT;
    s->dopsInUse = QUEUE_INIT;
    s->isOpen = true;
    s->isDiskLost = false;
    s->isReadOnly = ((info->flags & DISK_FLAG_READ_ONLY) == DISK_FLAG_READ_ONLY) ? true : false;
    s->wantsDop = false;
    s->writeErr = EOK;

    assert(self->nextAvailSessionId < INT_MAX);  // no wrap around
    self->nextAvailSessionId++;

    queue_add_last(&s->dopsCache, &dop->qe);
    s->qe = DEQUE_NODE_INIT;
    deque_add_last(&self->sessions, &s->qe);

    mtx_unlock(&self->interlock);

    *pOutSession = s;
    return EOK;

catch:
    kfree(s);
    return err;
}

void DiskCache_DestroySession(DiskCacheRef _Nonnull self, DiskSessionRef _Nullable s)
{
    if (s) {
        (void)DiskCache_CloseSession(self, s);
        kfree(s);
    }
}

blkcnt_t DiskCache_GetBlockCount(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s)
{
    return s->blockCount;
}

// Returns EOK if the disk for which the session 's' was opened is still in the
// drive. Otherwise returns ENOMEDIUM if the drive is empty and EDISKCHANGE if it
// contains another disk. Note that a session never recovers from the loss of its
// disk.
errno_t _DiskCache_GetDiskError(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s)
{
    if (!s->isDiskLost) {
        if (DiskDriver_GetCurrentDiskId(s->disk) == s->diskId) {
            return EOK;
        }
        s->isDiskLost = true;
    }

    return (DiskDriver_HasDisk(s->disk) || DiskDriver_IsDiskChangePending(s->disk)) ? EDISKCHANGE : ENOMEDIUM;
}

// Must be called before modified data of the session 's' is thrown away because
// it can not be written to disk. Remembers the first error. It is returned when
// the session is closed.
static void _DiskCache_NoteDataLoss(DiskSessionRef _Nonnull s, errno_t err)
{
    if (s->writeErr == EOK) {
        s->writeErr = err;
    }
}

// Discards the dirty blocks of the session 's' because they can not be written
// to disk. 'err' is the reason. The next access to one of these blocks reads it
// from the disk again. Blocks that are in use are skipped. They are discarded by
// a later call or when the session is closed. Must not be called while iterating
// the LRU chain.
static void _DiskCache_DiscardDirtyBlocks(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, errno_t err)
{
    bool didFree = false;

    deque_for_each(&self->lruChain, deque_node_t, it,
        DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

        if (pb->sessionId == s->sessionId && pb->flags.isDirty && pb->useCount == 0 && !DiskBlock_IsContentLocked(pb)) {
            _DiskCache_NoteDataLoss(s, err);
            _DiskCache_DestroyBlock(self, pb);
            didFree = true;
        }
    )

    if (didFree) {
        // Wake up _DiskCache_GetBlock() since there's room for new blocks now
        cnd_broadcast(&self->condition);
    }
}

// Same as _DiskCache_GetDiskError() but additionally frees all blocks of the
// session if its disk is gone. Dirty blocks are dropped too since there's no disk
// anymore to which we could write them. This is important because a dirty block
// is never reused and would take away space from other sessions. Blocks that are
// still in use are skipped. They are freed by a later call or when the session
// is closed. Must not be called while iterating the LRU chain.
static errno_t _DiskCache_CheckDisk(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s)
{
    const errno_t err = _DiskCache_GetDiskError(self, s);

    if (err != EOK) {
        bool didFree = false;

        deque_for_each(&self->lruChain, deque_node_t, it,
            DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

            if (pb->sessionId == s->sessionId && pb->useCount == 0 && !DiskBlock_IsContentLocked(pb)) {
                if (pb->flags.isDirty) {
                    _DiskCache_NoteDataLoss(s, err);
                }
                _DiskCache_DestroyBlock(self, pb);
                didFree = true;
            }
        )

        if (didFree) {
            // Wake up _DiskCache_GetBlock() since there's room for new blocks now
            cnd_broadcast(&self->condition);
        }
    }

    return err;
}

// Writes all dirty blocks of the session 's' to disk. Waits for blocks that are
// currently locked (e.g. being written by a concurrent sync). A pinned block is
// unpinned and written since the session is going away. A block whose write
// fails is marked clean because all blocks of the session are discarded right
// after this.
static void _DiskCache_FlushSessionForClose(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s)
{
    bool again = true;

    while (again) {
        const size_t myLruChainGeneration = self->lruChainGeneration;
        bool mustWait = false;
        bool didWrite = false;

        again = false;

        deque_for_each_reversed(&self->lruChain, deque_node_t, it,
            DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

            if (pb->sessionId == s->sessionId && pb->flags.isDirty) {
                if (DiskBlock_IsContentLocked(pb)) {
                    mustWait = true;
                }
                else {
                    pb->flags.isPinned = 0;
                    pb->useCount++;
                    const errno_t err1 = _DiskCache_SyncBlock(self, s, pb);

                    if (err1 != EOK && pb->flags.isDirty) {
                        _DiskCache_NoteDataLoss(s, err1);
                        pb->flags.isDirty = 0;
                        self->dirtyBlockCount--;
                    }
                    _DiskCache_PutBlock(self, pb);
                    didWrite = true;
                }
            }

            if (myLruChainGeneration != self->lruChainGeneration) {
                again = true;
                break;
            }
        )

        if (!again && mustWait) {
            // Wait for an unlock and then try again. However, only wait if we
            // didn't write anything in this pass. Writing a block drops the
            // interlock. So the block that we want to wait for may have been
            // unlocked in the meantime and we would wait for a wakeup that has
            // already happened. Look at the blocks again in this case
            if (!didWrite) {
                (void)cnd_wait(&self->condition, &self->interlock);
            }
            again = true;
        }
    }
}

// Returns true if an I/O operation of the session 's' is still in flight or a
// block of the session is still in use.
static bool _DiskCache_IsSessionBusy(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s)
{
    if (!queue_empty(&s->dopsInUse)) {
        return true;
    }

    deque_for_each(&self->lruChain, deque_node_t, it,
        DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

        if (pb->sessionId == s->sessionId && (pb->useCount > 0 || DiskBlock_IsContentLocked(pb))) {
            return true;
        }
    )

    return false;
}

// Closes the session. Waits until all active mappings have been unmapped,
// writes all dirty blocks of the session to disk, waits for still ongoing I/O
// operations of the session to finish and then frees all blocks and disk ops of
// the session. All future calls on the session return ENODEV. Returns the error
// of the first write whose data was lost, no matter when that happened.
errno_t DiskCache_CloseSession(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s)
{
    decl_try_err();

    mtx_lock(&self->interlock);
    if (s->isOpen) {
        while (s->activeMappingsCount > 0) {
            // DiskCache_UnmapBlock() always ends with an unlock of the block
            // content, which broadcasts the condition. So we get woken up for
            // every unmap without adding any extra work to the unmap path
            (void)cnd_wait(&self->condition, &self->interlock);
        }

        // No new mappings, prefetches or syncs from here on
        s->isOpen = false;


        // Write the dirty blocks of the session to disk
        _DiskCache_FlushSessionForClose(self, s);


        // Wait until all I/O operations of the session have finished (e.g.
        // async prefetches) and no one is using a block of the session anymore
        while (_DiskCache_IsSessionBusy(self, s)) {
            s->wantsDop = true;     // Makes _DiskCache_RelinquishDiskOp() wake us up
            (void)cnd_wait(&self->condition, &self->interlock);
        }
        s->wantsDop = false;


        // Free all blocks of the session
        deque_for_each(&self->lruChain, deque_node_t, it,
            DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

            if (pb->sessionId == s->sessionId) {
                _DiskCache_DestroyBlock(self, pb);
            }
        )
        // Wake up _DiskCache_GetBlock() since there's room for new blocks now
        cnd_broadcast(&self->condition);


        // Free the disk ops of the session
        while (!queue_empty(&s->dopsCache)) {
            DiskOp_Destroy((DiskOp*)queue_remove_first(&s->dopsCache));
        }


        deque_remove(&self->sessions, &s->qe);
        Object_Release(s->disk);
        s->disk = NULL;
        s->sessionId = 0;
        err = s->writeErr;
    }

    mtx_unlock(&self->interlock);

    return err;
}


// Triggers an asynchronous loading of the disk block data at the address
// (sessionId, lba)
static errno_t _DiskCache_PrefetchBlock(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, blkno_t lba)
{
    decl_try_err();
    DiskBlockRef pBlock = NULL;

    // Get the block
    err = _DiskCache_GetBlock(self, s, lba, kGetBlock_Allocate | kGetBlock_RecentUse | kGetBlock_Exclusive, &pBlock);
    if (err == EBUSY) {
        // Someone is using the block. Its data is either already available or
        // being loaded. Nothing to prefetch
        return EOK;
    }
    else if (err != EOK) {
        return err;
    }

    if (!pBlock->flags.hasData && pBlock->flags.op != kDiskBlockOp_Read) {
        err = _DiskCache_LockBlockContent(self, pBlock, kLockMode_Exclusive);

        if (err == EOK) {
            // Trigger the async read. Note that endIO() will unlock-and-put the
            // block for us.
            ASSERT_LOCKED_EXCLUSIVE(pBlock);
            err = _DiskCache_DoIO(self, s, pBlock, kDiskBlockOp_Read, false);
            if (err != EOK) {
                _DiskCache_UnlockContentAndPutBlock(self, pBlock);
            }
        }
        else {
            _DiskCache_PutBlock(self, pBlock);
        }
    }
    else {
        // Block content was never locked
        _DiskCache_PutBlock(self, pBlock);
    }

    return err;
}

// Triggers an asynchronous loading of the disk block data at the address
// (sessionId, lba)
errno_t DiskCache_PrefetchBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba)
{
    decl_try_err();

    mtx_lock(&self->interlock);
    if (s->isOpen) {
        err = _DiskCache_CheckDisk(self, s);
        if (err == EOK) {
            err = _DiskCache_PrefetchBlock(self, s, lba);
        }
    }
    else {
        err = ENODEV;
    }
    mtx_unlock(&self->interlock);

    return err;
}


// Check whether the given block has dirty data and write it synchronously to
// disk, if so. Waits until a client that holds the block content locked
// exclusively has unlocked it and joins a write that is already in progress.
// Returns once the block data is on the disk. The caller must hold a use
// reference on the block and must not hold the block content locked itself.
errno_t _DiskCache_SyncBlock(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, DiskBlockRef pBlock)
{
    decl_try_err();

    if (pBlock->flags.isDirty) {
        err = _DiskCache_LockBlockContent(self, pBlock, kLockMode_Shared);
        
        if (err == EOK) {
            ASSERT_LOCKED_SHARED(pBlock);

            // Someone may have written the block while we were waiting for the lock
            if (pBlock->flags.isDirty) {
                err = _DiskCache_DoIO(self, s, pBlock, kDiskBlockOp_Write, true);
            }
            _DiskCache_UnlockBlockContent(self, pBlock);
        }
    }

    return err;
}

// Returns the least recently used dirty block that can be written to disk right
// away: no one is using the block, it isn't locked and it isn't pinned. Blocks
// for which an earlier write has failed are only considered if 'didFail' is true
// and are the only blocks that are considered in this case.
static DiskBlockRef _Nullable _DiskCache_FindOldestDirtyBlock(DiskCacheRef _Nonnull _Locked self, bool didFail)
{
    deque_for_each_reversed(&self->lruChain, deque_node_t, it,
        DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

        if (pb->flags.isDirty && !pb->flags.isPinned && pb->useCount == 0 && !DiskBlock_IsContentLocked(pb)
            && (pb->flags.ioError != EOK) == didFail) {
            return pb;
        }
    )

    return NULL;
}

static DiskSessionRef _Nonnull _DiskCache_GetSessionForBlock(DiskCacheRef _Nonnull _Locked self, DiskBlockRef _Nonnull pBlock)
{
    deque_for_each(&self->sessions, struct DiskSession, it,
        if (it->sessionId == pBlock->sessionId) {
            return it;
        }
    )

    // A session frees all its blocks before it is taken off the session list
    abort();
    return NULL;
}

// Makes room in the cache by writing the least recently used dirty block to disk,
// no matter to which session it belongs. Moves on to the next older block if the
// write fails. A block that could not be written stays dirty and is only tried
// again if there is no other dirty block left. It is discarded if this write
// fails too: otherwise the blocks of a damaged disk could fill up the cache and
// no one would be able to use any other disk anymore.
// Returns true if the caller should check again whether a block is available. The
// interlock may have been dropped in this case. Returns false if there is no
// block that could be written right now. The interlock wasn't dropped then and
// the caller may wait for a block to become available.
// The caller must not hold a disk op. It may hold blocks mapped since we never
// wait for a content lock here.
bool _DiskCache_FlushOldestBlock(DiskCacheRef _Nonnull _Locked self)
{
    bool didTry = false;
    bool didFail = false;

    for (;;) {
        DiskBlockRef pb = _DiskCache_FindOldestDirtyBlock(self, didFail);

        if (pb == NULL) {
            if (didFail) {
                return didTry;
            }
            didFail = true;
            continue;
        }


        DiskSessionRef s = _DiskCache_GetSessionForBlock(self, pb);
        if (_DiskCache_CheckDisk(self, s) != EOK) {
            // The disk is gone and thus the block has been freed
            return true;
        }


        // The use reference keeps the session open until we are done
        didTry = true;
        pb->useCount++;
        const errno_t err = _DiskCache_SyncBlock(self, s, pb);
        _DiskCache_PutBlock(self, pb);

        if (err == EOK) {
            return true;
        }
        if (s->isReadOnly) {
            _DiskCache_DiscardDirtyBlocks(self, s, EROFS);
            return true;
        }
        if (didFail) {
            // Someone else may have started to use the block in the meantime
            if (pb->flags.isDirty && pb->useCount == 0 && !DiskBlock_IsContentLocked(pb)) {
                _DiskCache_NoteDataLoss(s, err);
                _DiskCache_DestroyBlock(self, pb);
                cnd_broadcast(&self->condition);
            }
            return true;
        }
    }
}

errno_t DiskCache_SyncBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba)
{
    decl_try_err();
    DiskBlockRef pBlock = NULL;

    mtx_lock(&self->interlock);

    if (s->isOpen) {
        // Find the block and sync it. Waits if someone is currently modifying
        // the block. A block that isn't cached has nothing to sync. Note that
        // the caller must not have the block mapped since this would deadlock.
        err = _DiskCache_CheckDisk(self, s);
        if (err == EOK) {
            err = _DiskCache_GetBlock(self, s, lba, 0, &pBlock);
        }
        if (err == EOK) {
            err = _DiskCache_SyncBlock(self, s, pBlock);
            _DiskCache_PutBlock(self, pBlock);

            if (err != EOK && s->isReadOnly) {
                _DiskCache_DiscardDirtyBlocks(self, s, EROFS);
            }
        }
        else if (err == ENOENT) {
            err = EOK;
        }
    }
    else {
        err = ENODEV;
    }

    mtx_unlock(&self->interlock);

    return err;
}

errno_t DiskCache_PinBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba)
{
    decl_try_err();
    DiskBlockRef pBlock = NULL;

    mtx_lock(&self->interlock);

    if (s->isOpen) {
        // Allocate the block if it isn't cached yet to ensure that the pin
        // isn't lost
        err = _DiskCache_CheckDisk(self, s);
        if (err == EOK && (err = _DiskCache_GetBlock(self, s, lba, kGetBlock_Allocate, &pBlock)) == EOK) {
            pBlock->flags.isPinned = 1;
            _DiskCache_PutBlock(self, pBlock);
        }
    }
    else {
        err = ENODEV;
    }

    mtx_unlock(&self->interlock);
    return err;
}

errno_t DiskCache_UnpinBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba)
{
    decl_try_err();
    DiskBlockRef pBlock = NULL;

    mtx_lock(&self->interlock);

    if (s->isOpen) {
        // A block that isn't cached isn't pinned
        if ((err = _DiskCache_GetBlock(self, s, lba, 0, &pBlock)) == EOK) {
            pBlock->flags.isPinned = 0;
            _DiskCache_PutBlock(self, pBlock);
        }
        else if (err == ENOENT) {
            err = EOK;
        }
    }
    else {
        err = ENODEV;
    }

    mtx_unlock(&self->interlock);
    return err;
}

errno_t DiskCache_MapBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, blkno_t lba, MapBlock mode, FSBlock* _Nonnull blk)
{
    decl_try_err();
    DiskBlockRef pBlock = NULL;

    blk->token = 0;
    blk->data = NULL;


    mtx_lock(&self->interlock);

    if (!s->isOpen) {
        throw(ENODEV);
    }


    // Do not hand out cached data if the disk is gone
    try(_DiskCache_CheckDisk(self, s));


    // A write-protected disk can only be read
    if (mode != kMapBlock_ReadOnly && s->isReadOnly) {
        throw(EROFS);
    }


    // Get and lock the block. Only time we can lock the block content shared is
    // when the caller asks for read-only and the block content already exists.
    // Lock for exclusive mode in all other cases.
    err = _DiskCache_GetBlock(self, s, lba, kGetBlock_Allocate | kGetBlock_RecentUse, &pBlock);
    if (err != EOK) {
        mtx_unlock(&self->interlock);
        return err;
    }

    // Note that locking may wait and that the previous lock holder may drop the
    // block data before it unlocks the block. A shared lock is useless in this
    // case because loading the data requires an exclusive lock. Try again then.
    LockMode lockMode;
    for (;;) {
        lockMode = (mode == kMapBlock_ReadOnly && pBlock->flags.hasData) ? kLockMode_Shared : kLockMode_Exclusive;
        err = _DiskCache_LockBlockContent(self, pBlock, lockMode);
        if (err != EOK) {
            _DiskCache_PutBlock(self, pBlock);
            mtx_unlock(&self->interlock);
            return err;
        }

        if (lockMode == kLockMode_Exclusive || pBlock->flags.hasData) {
            break;
        }
        _DiskCache_UnlockBlockContent(self, pBlock);
    }


    switch (mode) {
        case kMapBlock_Cleared:
            // We always clear the block data because we don't know whether the
            // data is all zero or not
            ASSERT_LOCKED_EXCLUSIVE(pBlock);
            memset(pBlock->data, 0, self->blockSize);
            pBlock->flags.hasData = 1;
            pBlock->flags.isReplaced = 1;
            break;

        case kMapBlock_Replace:
            // Caller accepts whatever is currently in the buffer since it's
            // going to replace every byte anyway.
            ASSERT_LOCKED_EXCLUSIVE(pBlock);
            pBlock->flags.hasData = 1;
            pBlock->flags.isReplaced = 1;
            break;

        case kMapBlock_Update:
            ASSERT_LOCKED_EXCLUSIVE(pBlock);
            if (!pBlock->flags.hasData) {
                err = _DiskCache_DoIO(self, s, pBlock, kDiskBlockOp_Read, true);
                if (err == EOK && pBlock->flags.ioError != EOK) {
                    err = pBlock->flags.ioError;
                }
            }
            break;

        case kMapBlock_ReadOnly:
            if (!pBlock->flags.hasData) {
                ASSERT_LOCKED_EXCLUSIVE(pBlock);

                err = _DiskCache_DoIO(self, s, pBlock, kDiskBlockOp_Read, true);
                if (err == EOK && pBlock->flags.ioError != EOK) {
                    err = pBlock->flags.ioError;
                }
            }

            // We also hold the exclusive lock if someone else has loaded the data
            // while we were waiting for the lock
            if (lockMode == kLockMode_Exclusive) {
                _DiskCache_DowngradeBlockContentLock(self, pBlock);
            }
            break;

        default:
            abort();
            break;
    }

catch:
    if (pBlock) {
        if (err == EOK) {
            blk->token = (intptr_t)pBlock;
            blk->data = pBlock->data;
            s->activeMappingsCount++;
        }
        else {
            _DiskCache_UnlockContentAndPutBlock(self, pBlock);
        }
    }

    mtx_unlock(&self->interlock);

    return err;
}


errno_t DiskCache_UnmapBlock(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s, intptr_t token, WriteBlock mode)
{
    decl_try_err();
    DiskBlockRef pBlock = (DiskBlockRef)token;

    if (pBlock == NULL) {
        return EOK;
    }
#if defined(__FORCE_WRITES_SYNC)
    if (mode == kWriteBlock_Deferred) {
        mode = kWriteBlock_Sync;
    }
#endif

    mtx_lock(&self->interlock);

    if (!s->isOpen) {
        throw(ENODEV);
    }

    if (mode != kWriteBlock_None) {
        err = _DiskCache_GetDiskError(self, s);
        if (err == EOK && s->isReadOnly) {
            err = EROFS;
        }
    }
    if (err != EOK) {
        // The disk disappeared or turned out to be write-protected while the
        // block was mapped. The modified data has nowhere to go. Drop it so that
        // the next mapping reads the block from disk
        ASSERT_LOCKED_EXCLUSIVE(pBlock);
        _DiskCache_NoteDataLoss(s, err);
        if (pBlock->flags.isDirty) {
            pBlock->flags.isDirty = 0;
            self->dirtyBlockCount--;
        }
        DiskBlock_PurgeData(pBlock, self->blockSize);
        mode = kWriteBlock_None;
        pBlock->flags.isReplaced = 0;
    }

    switch (mode) {
        case kWriteBlock_None:
            if (pBlock->flags.isReplaced) {
                // The block was mapped cleared or for replacement and the
                // caller doesn't want it written back. Its data neither
                // matches the disk nor a pending deferred write anymore. Drop
                // the data so that the next mapping reads the block from disk
                ASSERT_LOCKED_EXCLUSIVE(pBlock);
                if (pBlock->flags.isDirty) {
                    pBlock->flags.isDirty = 0;
                    self->dirtyBlockCount--;
                }
                DiskBlock_PurgeData(pBlock, self->blockSize);
            }
            break;

        case kWriteBlock_Sync:
            // We must be holding the exclusive lock here
            ASSERT_LOCKED_EXCLUSIVE(pBlock);

            _DiskCache_DowngradeBlockContentLock(self, pBlock);
            ASSERT_LOCKED_SHARED(pBlock);
            err = _DiskCache_DoIO(self, s, pBlock, kDiskBlockOp_Write, true);

            if (err != EOK && pBlock->flags.isDirty == 0) {
                // The write failed (or the block is pinned). Mark the block
                // dirty so that the modified data isn't dropped from the cache
                // and a later sync retries the write
                pBlock->flags.isDirty = 1;
                self->dirtyBlockCount++;
            }
            break;

        case kWriteBlock_Deferred:
            // We must be holding the exclusive lock here
            ASSERT_LOCKED_EXCLUSIVE(pBlock);

            if (pBlock->flags.isDirty == 0) {
                // Forget the error of an earlier I/O operation. The error of a
                // dirty block tells whether writing it has failed before. See
                // _DiskCache_FindOldestDirtyBlock()
                pBlock->flags.ioError = EOK;
                pBlock->flags.isDirty = 1;
                self->dirtyBlockCount++;
                // Block data will be written out when needed
            }
            break;

        default:
            abort();
            break;
    }
    pBlock->flags.isReplaced = 0;
    s->activeMappingsCount--;

    _DiskCache_UnlockContentAndPutBlock(self, pBlock);

    if (mode == kWriteBlock_Sync && err != EOK && s->isReadOnly) {
        _DiskCache_DiscardDirtyBlocks(self, s, EROFS);
    }

catch:
    mtx_unlock(&self->interlock);

    return err;
}

// Synchronously writes all dirty disk blocks belonging to the session 's' to
// disk. Discards them if the disk is write-protected. Returns EOK if no data of the
// session was lost. Otherwise returns the first error that we ran into or, if there was
// none, the error of the first write whose data was lost at some earlier time. Note that
// a write-protected or removed disk is not an error if there was nothing to write.
// Does nothing if the session is closed: DiskCache_CloseSession() writes all data and
// returns the error to its caller.
// Waits for dirty blocks that are locked. So the caller must not have a block mapped.
errno_t DiskCache_Sync(DiskCacheRef _Nonnull self, DiskSessionRef _Nonnull s)
{
    decl_try_err();

    mtx_lock(&self->interlock);
    if (!s->isOpen) {
        throw(EOK);
    }
    if (_DiskCache_CheckDisk(self, s) != EOK) {
        // The dirty blocks are gone together with the disk
        throw(s->writeErr);
    }

    if (self->dirtyBlockCount > 0 && !s->isReadOnly) {
        bool done = false;

        // We push dirty blocks to the disk, starting at the block that has been
        // sitting dirty in memory for the longest time. Note that we drop the
        // interlock while writing the block to the disk. This is why we need to
        // check here whether the LRU chain has changed on us while we were unlocked.
        // If so, we restart the iteration.
        while (!done) {
            // Take a fresh snapshot of the generation for every pass. Otherwise
            // a pass that was restarted because of a LRU chain change would
            // see the same mismatch again and loop forever
            const size_t myLruChainGeneration = self->lruChainGeneration;

            done = true;

            deque_for_each_reversed(&self->lruChain, deque_node_t, it,
                DiskBlockRef pb = DiskBlockFromLruChainPointer(it);

                if (pb->flags.isDirty && !pb->flags.isPinned
                    && pb->sessionId == s->sessionId) {
                    // Take a use reference while we write the block since
                    // we drop the interlock while waiting for the write
                    pb->useCount++;

                    // Note that this locks the block content in shared mode.
                    // So we wait right here until a block that is mapped for
                    // modification has been unmapped. This is what ensures
                    // that we never write a partially modified block to disk.
                    // It also joins a write that is already in progress
                    const errno_t err1 = _DiskCache_SyncBlock(self, s, pb);
                    _DiskCache_PutBlock(self, pb);
                
                    if (err == EOK) {
                        // Return the first error that we encountered. However,
                        // we continue flushing as many blocks as we can
                        err = err1;
                    }
                    if (s->isReadOnly) {
                        // No point in trying the other blocks
                        break;
                    }
                }

                if (myLruChainGeneration != self->lruChainGeneration) {
                    done = false;
                    break;
                }
            )
        }
    }

    if (s->isReadOnly) {
        _DiskCache_DiscardDirtyBlocks(self, s, EROFS);
        if (s->writeErr != EOK) {
            // Our caller wants to know that the disk is write-protected
            err = EROFS;
        }
    }
    else if (err == EOK) {
        err = s->writeErr;
    }

catch:
    mtx_unlock(&self->interlock);

    return err;
}
