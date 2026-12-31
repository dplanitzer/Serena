// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "DiskCachePriv.h"
#include <assert.h>
#include <ext/nanotime.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>


static void _on_disk_op_done(DiskCacheRef _Nullable self, DiskOp* _Nullable op, errno_t err, ssize_t rlen);


// Define to force all writes to be synchronous
//#define __FORCE_WRITES_SYNC 1


errno_t DiskOp_Create(blkcnt_t clusterSize, DiskCacheRef _Nonnull cache, DiskOp* _Nullable * _Nonnull pOutOp)
{
    decl_try_err();
    const size_t iov_size = sizeof(struct iovec) * clusterSize;
    const size_t blk_size = sizeof(DiskBlockRef) * clusterSize;
    const size_t op_size = sizeof(struct DiskOp) + blk_size + iov_size;
    DiskOp* p = NULL;

    err = kalloc(op_size, (void*)&p);
    if (err == EOK) {
        p->qe = QUEUE_NODE_INIT;
        p->completion.f = (IOCompletionFunc)_on_disk_op_done;
        p->completion.ctx = cache;
        p->completion.arg = p;
        p->cnt = 0;
        p->iov = (iovec_t*)(((char*)p) + sizeof(DiskOp) + blk_size);
    }

    *pOutOp = p;
    return err;
}

void DiskOp_Destroy(DiskOp* _Nullable op)
{
    kfree(op);
}


// Blocks the caller until the given block has finished the given I/O operation
// type. Expects to be called with the lock held. This wait can not be aborted:
// the caller must not unlock the block while the I/O operation is still in
// flight since the disk driver would otherwise transfer data from/to a block
// that someone else may already be using.
static void _DiskCache_WaitIO(DiskCacheRef _Nonnull _Locked self, DiskBlockRef _Nonnull pBlock, DiskBlockOp op)
{
    while (pBlock->flags.op == op) {
        (void)cnd_wait(&self->condition, &self->interlock);
    }
}

static DiskOp* _Nonnull _DiskCache_AcquireDiskOp(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s)
{
    while (queue_empty(&s->dopsCache)) {
        s->wantsDop = true;
        // Retry if the wait fails: the loop re-checks the condition
        (void)cnd_wait(&self->condition, &self->interlock);
    }
    s->wantsDop = false;

    DiskOp* dop = (DiskOp*)queue_remove_first(&s->dopsCache);
    dop->session = s;
    queue_add_first(&s->dopsInUse, &dop->qe);
    
    return dop;
}

static void _DiskCache_RelinquishDiskOp(DiskCacheRef _Nonnull _Locked self, DiskOp* _Nonnull dop)
{
    DiskSessionRef s = dop->session;

    queue_node_t* prev = NULL;

    // Remove 'dop'
    queue_for_each(&s->dopsInUse, queue_node_t, it,
        if (it == &dop->qe) {
            break;
        }
        prev = it;
    )
    queue_remove(&s->dopsInUse, prev, &dop->qe);
    queue_add_first(&s->dopsCache, &dop->qe);

    if (s->wantsDop) {
        cnd_broadcast(&self->condition);
    }
}

// Tries to acquire the cluster neighbor block at 'lba' for reading. Returns
// true and the block locked exclusively and marked for an async read if the
// block exists or could be created, its content isn't locked, it has no data,
// it isn't being read right now and it isn't known to be unreadable. Returns
// false otherwise.
static bool _DiskCache_AcquireClusterNeighbor(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, blkno_t lba, DiskBlockRef _Nullable * _Nonnull pOutBlock)
{
    DiskBlockRef pOther;

    *pOutBlock = NULL;

    // We pass kGetBlock_Allocate because the whole point of the cluster read is
    // to have the disk driver read in neighbor blocks that don't exist in the
    // cache yet, so that we can cache them. kGetBlock_Speculative puts a new
    // block at the end of the LRU chain since nobody asked for it yet.
    // _DiskCache_GetBlock() returns EBUSY if the block content is currently locked
    if (_DiskCache_GetBlock(self, s, lba, kGetBlock_Allocate | kGetBlock_Exclusive | kGetBlock_Speculative, &pOther) != EOK) {
        return false;
    }

    if (!pOther->flags.hasData && pOther->flags.op != kDiskBlockOp_Read && !pOther->flags.isUnreadable
        && _DiskCache_LockBlockContent(self, pOther, kLockMode_Exclusive) == EOK) {
        // Trigger the async read. Note that endIO() will unlock-and-put the
        // block for us.
        ASSERT_LOCKED_EXCLUSIVE(pOther);
        pOther->exclusiveOwner = NULL;      // The lock is owned by the async read now
        pOther->flags.op = kDiskBlockOp_Read;
        pOther->flags.async = 1;
        pOther->flags.ioError = EOK;

        *pOutBlock = pOther;
        return true;
    }

    _DiskCache_PutBlock(self, pOther);
    return false;
}

// Undoes a disk op that could not be submitted to the disk driver. The disk
// driver never calls the completion of an op that it didn't accept. Resets the
// I/O state of all blocks in the op, unlocks and puts all blocks except
// 'pBlock' (cluster neighbors), and relinquishes the op. The caller of
// _DiskCache_DoIO() remains responsible for unlocking and putting 'pBlock'.
static void _DiskCache_AbortDiskOp(DiskCacheRef _Nonnull _Locked self, DiskOp* _Nonnull dop, DiskBlockRef _Nonnull pBlock, errno_t err)
{
    if (dop->type == kIODiskCommand_Write && err == EROFS) {
        // The disk is write-protected. Whoever started the write discards the
        // dirty blocks of the session
        dop->session->isReadOnly = true;
    }

    for (int i = 0; i < dop->cnt; i++) {
        DiskBlockRef pb = dop->blk[i];

        pb->flags.op = kDiskBlockOp_Idle;
        pb->flags.async = 0;
        pb->flags.ioError = err;

        if (pb != pBlock) {
            _DiskCache_UnlockContentAndPutBlock(self, pb);
        }
    }

    // Someone may have joined the I/O operation while the interlock was dropped
    // for the submission. Wake up WaitIO()
    cnd_broadcast(&self->condition);

    _DiskCache_RelinquishDiskOp(self, dop);
}

// Submits the disk op 'dop' to the disk driver. The op transfers consecutive
// blocks starting at 'lba'. All blocks in the op must be locked and their I/O
// state must be set up. Undoes the op if the disk driver doesn't accept it. See
// _DiskCache_AbortDiskOp() for what this means for 'pBlock'.
// Drops the interlock while calling the disk driver because we don't know what
// the driver does and how long it takes. So the op may already be done by the
// time this function returns. The caller must not access the op anymore after
// that. It may only access 'pBlock' if this is a synchronous I/O operation or if
// an error is returned. The other blocks belong to the op in any case.
static errno_t _DiskCache_SubmitDiskOp(DiskCacheRef _Nonnull _Locked self, DiskOp* _Nonnull dop, blkno_t lba, DiskBlockRef _Nonnull pBlock)
{
    decl_try_err();
    DiskSessionRef s = dop->session;
    DiskDriverRef disk = s->disk;

    // Compute the byte offset in off_t: blkno_t and size_t are 32 bit wide and
    // the product would wrap around for disks >= 4GB
    const off_t offset = (off_t)lba * (off_t)s->s2bFactor * (off_t)s->sectorSize;

    mtx_unlock(&self->interlock);
    if (dop->type == kIODiskCommand_Read) {
        err = DiskDriver_ReadAsync(disk, dop->iov, dop->cnt, offset, &dop->completion);
    }
    else {
        err = DiskDriver_WriteAsync(disk, dop->iov, dop->cnt, offset, &dop->completion);
    }
    mtx_lock(&self->interlock);

    if (err != EOK) {
        _DiskCache_AbortDiskOp(self, dop, pBlock, err);
    }

    return err;
}

// Starts reading 'pBlock' and also the blocks around it if 'isClustered' is true.
static errno_t _DiskCache_StartReadOp(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, DiskBlockRef _Nonnull pBlock, bool isClustered, bool isSync)
{
    DiskOp* p = _DiskCache_AcquireDiskOp(self, s);

    // This is experimental: read all sectors in a single R/W cluster in one
    // go. This allows us to cache everything from a track right away. This makes
    // sense for track orientated disk drives like the Amiga disk drive.
    // The driver fills the iovecs from consecutive sectors. Thus we only read
    // the contiguous run of blocks around 'pBlock' that need reading. The run
    // ends at the first neighbor that already has data, is locked, is being read
    // right now or is known to be unreadable.
    const blkcnt_t nBlocksToCluster = (isClustered) ? s->blocksPerCluster : 1;
    const blkno_t lbaClusterStart = (nBlocksToCluster > 1) ? pBlock->lba / nBlocksToCluster * nBlocksToCluster : pBlock->lba;
    const blkno_t lbaClusterEnd = lbaClusterStart + nBlocksToCluster;
    blkno_t lbaRunStart = pBlock->lba;
    blkcnt_t n = 0;
    DiskBlockRef pOther;

    p->type = kIODiskCommand_Read;


    // Neighbors below 'pBlock'. These are collected in descending LBA order
    while (lbaRunStart > lbaClusterStart && _DiskCache_AcquireClusterNeighbor(self, s, lbaRunStart - 1, &pOther)) {
        p->blk[n++] = pOther;
        lbaRunStart--;
    }

    // Put them in ascending LBA order
    for (blkcnt_t i = 0; i < n / 2; i++) {
        DiskBlockRef t = p->blk[i];

        p->blk[i] = p->blk[n - 1 - i];
        p->blk[n - 1 - i] = t;
    }


    // 'pBlock' itself
    pBlock->flags.op = kDiskBlockOp_Read;
    pBlock->flags.async = (isSync) ? 0 : 1;
    if (!isSync) {
        // The lock is owned by the async read now
        pBlock->exclusiveOwner = NULL;
    }
    pBlock->flags.ioError = EOK;
    p->blk[n++] = pBlock;


    // Neighbors above 'pBlock'
    for (blkno_t lba = pBlock->lba + 1; lba < lbaClusterEnd; lba++) {
        if (!_DiskCache_AcquireClusterNeighbor(self, s, lba, &pOther)) {
            break;
        }
        p->blk[n++] = pOther;
    }


    for (blkcnt_t i = 0; i < n; i++) {
        p->iov[i].iov_base = p->blk[i]->data;
        p->iov[i].iov_len = self->blockSize - s->trailPadSize;
    }
    p->cnt = (int)n;

    return _DiskCache_SubmitDiskOp(self, p, lbaRunStart, pBlock);
}

// Returns the cluster neighbor block at 'lba' if it may be written together with
// other blocks of the cluster and NULL otherwise. The block must be cached and
// have data, it must not be pinned and no one may be holding its content lock.
static DiskBlockRef _Nullable _DiskCache_FindWritableNeighbor(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, blkno_t lba)
{
    DiskBlockRef pb = _DiskCache_FindBlock(self, s, lba);

    if (pb && pb->flags.hasData && !pb->flags.isPinned && pb->flags.op == kDiskBlockOp_Idle && !DiskBlock_IsContentLocked(pb)) {
        return pb;
    }

    return NULL;
}

static errno_t _DiskCache_StartWriteOp(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, DiskBlockRef _Nonnull pBlock, bool isSync)
{
    // Note that the interlock isn't dropped between acquiring the disk op and
    // submitting it
    DiskOp* p = _DiskCache_AcquireDiskOp(self, s);

    // Write all dirty blocks in the R/W cluster of 'pBlock' in one go. A track
    // orientated disk drive like the Amiga disk drive always writes a whole
    // track. So this turns up to a track worth of block writes into a single
    // track write.
    // The driver writes the iovecs to consecutive sectors. Thus we can only
    // write a contiguous run of blocks. Clean blocks between dirty blocks are
    // written too to keep the run going: their data is the same as on the disk.
    // The run always begins and ends with a dirty block or 'pBlock'.
    const blkcnt_t nBlocksToCluster = s->blocksPerCluster;
    const blkno_t lbaClusterStart = (nBlocksToCluster > 1) ? pBlock->lba / nBlocksToCluster * nBlocksToCluster : pBlock->lba;
    const blkno_t lbaClusterEnd = lbaClusterStart + nBlocksToCluster;
    blkno_t lbaRunStart = pBlock->lba;
    blkno_t lbaRunEnd = pBlock->lba + 1;
    DiskBlockRef pOther;

    for (blkno_t lba = pBlock->lba; lba > lbaClusterStart; lba--) {
        pOther = _DiskCache_FindWritableNeighbor(self, s, lba - 1);
        if (pOther == NULL) {
            break;
        }
        if (pOther->flags.isDirty) {
            lbaRunStart = lba - 1;
        }
    }

    for (blkno_t lba = pBlock->lba + 1; lba < lbaClusterEnd; lba++) {
        pOther = _DiskCache_FindWritableNeighbor(self, s, lba);
        if (pOther == NULL) {
            break;
        }
        if (pOther->flags.isDirty) {
            lbaRunEnd = lba + 1;
        }
    }


    p->type = kIODiskCommand_Write;
    p->cnt = 0;

    for (blkno_t lba = lbaRunStart; lba < lbaRunEnd; lba++) {
        DiskBlockRef pb = pBlock;

        if (lba != pBlock->lba) {
            // Note that endIO() will unlock-and-put the block for us. Taking the
            // lock never waits since we know that the block isn't locked.
            pb = _DiskCache_FindBlock(self, s, lba);
            pb->useCount++;
            pb->shareCount++;
        }
        ASSERT_LOCKED_SHARED(pb);

        pb->flags.op = kDiskBlockOp_Write;
        pb->flags.async = (pb == pBlock && isSync) ? 0 : 1;
        pb->flags.ioError = EOK;

        p->iov[p->cnt].iov_base = pb->data;
        p->iov[p->cnt].iov_len = self->blockSize - s->trailPadSize;
        p->blk[p->cnt] = pb;
        p->cnt++;
    }

    return _DiskCache_SubmitDiskOp(self, p, lbaRunStart, pBlock);
}

// Starts an operation to read the contents of the provided block from disk or
// to write it to disk. Must be called with the block locked in exclusive mode.
// Waits until the I/O operation is finished if 'isSync' is true. A synchronous
// I/O operation returns with the block locked in exclusive mode. If 'isSync' is
// false then the I/O operation is executed asynchronously and the block is
// unlocked and put once the I/O operation is done.
// A synchronous I/O operation returns the error of the read or write. An
// asynchronous one returns only whether it could be started. If the operation
// could not be started, the block keeps its lock and the caller remains
// responsible for unlocking and putting it.
// Drops the interlock while it submits the I/O operation, even if 'isSync' is
// false or an error is returned. The caller must not access 'pBlock' anymore
// after an asynchronous I/O operation has been started successfully.
//
// NOTE: this function assumes that the data of a block that should be read from
// disk is zeroed out.
errno_t _DiskCache_DoIO(DiskCacheRef _Nonnull _Locked self, DiskSessionRef _Nonnull s, DiskBlockRef _Nonnull pBlock, DiskBlockOp op, bool isSync)
{
    decl_try_err();

    // Assert that if there is a I/O operation currently ongoing, that it is of
    // the same kind as 'op'. See the requirements at the top of this file.
    assert(pBlock->flags.op == kDiskBlockOp_Idle || pBlock->flags.op == op);


    // Reject a write if the block is pinned
    if (op == kDiskBlockOp_Write && pBlock->flags.isPinned) {
        return ENXIO;
    }


    // Don't bother the disk with a write that is going to fail
    if (op == kDiskBlockOp_Write && s->isReadOnly) {
        return EROFS;
    }


    // Just join an already ongoing I/O operation if one is active (and of the
    // same type as 'op')
    if (pBlock->flags.op == op) {
        if (!isSync) {
            return EOK;
        }
    }
    else {
        // Never start a disk request if the disk of this session is gone. The
        // drive may contain a different disk now
        err = _DiskCache_GetDiskError(self, s);
        if (err != EOK) {
            return err;
        }


        // Start a new disk request
        switch (op) {
            case kDiskBlockOp_Read:
                err = _DiskCache_StartReadOp(self, s, pBlock, true, isSync);
                break;

            case kDiskBlockOp_Write:
                err = _DiskCache_StartWriteOp(self, s, pBlock, isSync);
                break;

            default:
                abort();
        }
    }

    if (err == EOK && isSync) {
        _DiskCache_WaitIO(self, pBlock, op);
        // The lock is now held in exclusive mode again

        // Return the error of the read or write
        err = pBlock->flags.ioError;


        // A cluster read stops at the first block that can not be read. Read
        // our block by itself if it wasn't the one that caused the failure
        if (op == kDiskBlockOp_Read && err == EIO && !pBlock->flags.isUnreadable) {
            err = _DiskCache_GetDiskError(self, s);
            if (err == EOK) {
                err = _DiskCache_StartReadOp(self, s, pBlock, false, true);
            }
            if (err == EOK) {
                _DiskCache_WaitIO(self, pBlock, op);
                err = pBlock->flags.ioError;
            }
        }
    }

    return err;
}


// Must be called by the disk driver when it's done with a block.
// Expects that the block lock is held:
// - read: exclusively
// - write: shared
// If the operation is:
// - async: unlocks and puts the block
// - sync: wakes up the clients that are waiting on the block and leaves the block
//         locked exclusively
static void _DiskCache_OnBlockRequestDone(DiskCacheRef _Locked _Nonnull self, DiskBlockRef _Nonnull pBlock, int type, errno_t status)
{
    const bool isAsync = pBlock->flags.async ? true : false;

    switch (type) {
        case kIODiskCommand_Read:
            ASSERT_LOCKED_EXCLUSIVE(pBlock);
            // Holding the exclusive lock here
            if (status == EOK) {
                pBlock->flags.hasData = 1;
            }
            break;

        case kIODiskCommand_Write:
            ASSERT_LOCKED_SHARED(pBlock);
            if (status == EOK && pBlock->flags.isDirty) {
                pBlock->flags.isDirty = 0;
                self->dirtyBlockCount--;
            }
            break;

        default:
            abort();
            break;
    }

    // Synchronous reads and writes report this error to their caller.
    // A failed write leaves the block dirty, so that a later sync retries it
    pBlock->flags.ioError = status;
    pBlock->flags.async = 0;
    pBlock->flags.op = kDiskBlockOp_Idle;

    if (isAsync) {
        // Drops exclusive lock if this is a read op
        // Drops shared lock if this is a write op
        _DiskCache_UnlockContentAndPutBlock(self, pBlock);
        // Unlocked here 
    }
    else {
        // Wake up WaitIO()
        cnd_broadcast(&self->condition);
        // Will return with the lock held in exclusive or shared mode depending
        // on the type of I/O operation we did
    }
}

static void _on_disk_op_done(DiskCacheRef _Nullable self, DiskOp* _Nullable dop, errno_t err, ssize_t rlen)
{
    // The driver transferred the first 'rlen' bytes successfully. 'err' is the
    // error that stopped the transfer. Blocks inside 'rlen' succeeded; all
    // other blocks failed with 'err' or with EIO if the transfer was short
    // without an error.
    bool isFirstFailure = true;

    mtx_lock(&self->interlock);
    if (dop->type == kIODiskCommand_Write && err == EROFS) {
        // The disk is write-protected. Whoever started the write discards the
        // dirty blocks of the session
        dop->session->isReadOnly = true;
    }

    for (int i = 0; i < dop->cnt; i++) {
        DiskBlockRef pBlock = dop->blk[i];
        const ssize_t blen = (ssize_t)dop->iov[i].iov_len;
        errno_t blkErr;

        if (rlen >= blen) {
            rlen -= blen;
            blkErr = EOK;
        }
        else {
            rlen = 0;
            blkErr = (err != EOK) ? err : EIO;
        }

        if (dop->type == kIODiskCommand_Read) {
            // The driver never got to the blocks after the first failed one
            pBlock->flags.isUnreadable = (blkErr == EIO && isFirstFailure) ? 1 : 0;
        }
        if (blkErr != EOK) {
            isFirstFailure = false;
        }

        _DiskCache_OnBlockRequestDone(self, pBlock, dop->type, blkErr);
    }

    _DiskCache_RelinquishDiskOp(self, dop);
    mtx_unlock(&self->interlock);
}
