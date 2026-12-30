// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include "Filesystem.h"
#include "FSUtilities.h"
#include <assert.h>
#include <ext/atomic.h>
#include <ext/hash.h>
#include <ext/nanotime.h>
#include <handler/InodeHandler.h>
#include <kpi/fd.h>
#include <kpi/file.h>


#define IN_CACHED_HASH_CHAINS_COUNT 16
#define IN_CACHED_HASH_CHAINS_MASK  (IN_CACHED_HASH_CHAINS_COUNT - 1)

#define IN_CACHED_HASH_INDEX(__inid) \
(hash_scalar(__inid) & IN_CACHED_HASH_CHAINS_MASK)

#define InodeFromHashChainPointer(__ptr) \
(InodeRef) (((uint8_t*)__ptr) - offsetof(struct Inode, sibling))


#define IN_READING_HASH_CHAINS_COUNT 4
#define IN_READING_HASH_CHAINS_MASK  (IN_READING_HASH_CHAINS_COUNT - 1)

#define IN_READING_HASH_INDEX(__inid) \
(hash_scalar(__inid) & IN_READING_HASH_CHAINS_MASK)

#define MAX_CACHED_RDNODES  4


typedef struct RDnode {
    deque_node_t    sibling;
    ino_t           id;
} RDnode;


// Returns the next available FSID.
static fsid_t Filesystem_GetNextAvailableId(void)
{
    // XXX want to:
    // XXX make sure the generated id isn't actually in use by someone else
    static volatile atomic_int gNextAvailableId = 1;
    return (fsid_t) atomic_int_fetch_add(&gNextAvailableId, 1);
}

errno_t Filesystem_Create(Class* pClass, FSContainerRef _Nullable fsContainer, FilesystemRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    FilesystemRef self;

    try(Object_Create(pClass, 0, (void**)&self));
    try(FSAllocateCleared(sizeof(deque_t) * IN_CACHED_HASH_CHAINS_COUNT, (void**)&self->inCached));
    try(FSAllocateCleared(sizeof(deque_t) * IN_READING_HASH_CHAINS_COUNT, (void**)&self->inReading));
    
    if (fsContainer) {
        self->container = Object_Retain(fsContainer);
    }
    self->fsid = Filesystem_GetNextAvailableId();
    cnd_init(&self->inCondVar);
    mtx_init(&self->inLock);
    self->state = kFilesystemState_Idle;

    *pOutSelf = self;
    return EOK;

catch:
    Object_Release(self);
    *pOutSelf = NULL;
    return err;
}

void Filesystem_deinit(FilesystemRef _Nonnull self)
{
    if (self->state == kFilesystemState_Active) {
        // This should never happen because a filesystem can not be destroyed
        // as long as inodes are still alive
        abort();
    }

    FSDeallocate(self->inCached);
    self->inCached = NULL;

    FSDeallocate(self->inReading);
    self->inReading = NULL;

    Object_Release(self->container);
    self->container = NULL;

    mtx_deinit(&self->inLock);
    cnd_deinit(&self->inCondVar);
}

static errno_t _Filesystem_PrepReadingNode(FilesystemRef _Nonnull self, ino_t id, RDnode* _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    RDnode* rdp;

    if (self->inReadingCacheCount > 0) {
        rdp = (RDnode*)deque_remove_first(&self->inReadingCache);
        self->inReadingCacheCount--;
    }
    else {
        err = FSAllocateCleared(sizeof(RDnode), (void**)&rdp);
    }

    if (err == EOK) {
        rdp->id = id;
        deque_add_first(&self->inReading[IN_READING_HASH_INDEX(id)], &rdp->sibling);
        self->inReadingCount++;
    }

    *pOutNode = rdp;
    return err;
}

static void _Filesystem_FinReadingNode(FilesystemRef _Nonnull self, RDnode* _Nonnull rdp)
{
    deque_remove(&self->inReading[IN_READING_HASH_INDEX(rdp->id)], &rdp->sibling);
    self->inReadingCount--;

    if (self->inReadingCacheCount < MAX_CACHED_RDNODES) {
        deque_add_first(&self->inReadingCache, &rdp->sibling);
        self->inReadingCacheCount++;
    }
    else {
        FSDeallocate(rdp);
    }
}

static errno_t _Filesystem_AcquireNodeWithId(FilesystemRef _Nonnull self, ino_t id, InodeRef _Nullable * _Nonnull pOutNode)
{
    decl_try_err();
    InodeRef ip = NULL;
    bool doBroadcast = false;

    // Don't return inodes if we aren't active
    if (self->state != kFilesystemState_Active) {
        return ENXIO;
    }


retry:
    // Check whether we already got the inode cached
    deque_for_each(&self->inCached[IN_CACHED_HASH_INDEX(id)], struct Inode, it,
        InodeRef curNode = InodeFromHashChainPointer(it);

        if (Inode_GetId(curNode) == id) {
            ip = curNode;
            break;
        }
    )


    if (ip == NULL) {
        // Check whether someone else already kicked off the process of reading
        // the inode off the disk. We'll wait if that's the case.
        bool isReading = false;

        deque_for_each(&self->inReading[IN_READING_HASH_INDEX(id)], struct RDnode, it,
            if (it->id == id) {
                isReading = true;
                break;
            }
        )

        if (isReading) {
            self->inReadingWaiterCount++;
            try_bang(cnd_wait(&self->inCondVar, &self->inLock));
            self->inReadingWaiterCount--;
            goto retry;
        }
    }



    if (ip) {
        // If the node is cached or in the process of being written back to disk -> return it
        // If the node is in the process of being deleted -> return NULL (not found)
        //
        // If node is being written back: we return it right away. The node is locked
        // until the write back is done. Thus the caller will block on the inode lock
        // when it tries to access it.
        if (ip->state == kInodeState_Deleting) {
            ip = NULL;
            err = ENOENT;
        }
    }
    else {
        // The inode doesn't exist yet. Need to trigger a read from the disk. We'll
        // create a (temporary) RDnode to track the fact that the inode is in the
        // process of reading off the disk. The actual read is done outside of the
        // inode management locking scope so that we don't block other folks from
        // doing inode management while we're busy hitting the disk.
        RDnode* rdp = NULL;
        
        err = _Filesystem_PrepReadingNode(self, id, &rdp);
        if (err == EOK) {
            mtx_unlock(&self->inLock);
            err = Filesystem_OnAcquireNode(self, id, &ip);
            mtx_lock(&self->inLock);

            _Filesystem_FinReadingNode(self, rdp);
        }

        if (err == EOK) {
            deque_add_first(&self->inCached[IN_CACHED_HASH_INDEX(id)], &ip->sibling);
            self->inCachedCount++;
            ip->state = kInodeState_Cached;
        }

        // Wake waiters no matter whether reading has succeeded or failed
        doBroadcast = (self->inReadingWaiterCount > 0) ? true : false;
    }

    if (ip) {
        ip->useCount++;
    }

catch:
    if (doBroadcast) {
        cnd_broadcast(&self->inCondVar);
    }

    *pOutNode = ip;
    return err;
}

errno_t Filesystem_AcquireNodeWithId(FilesystemRef _Nonnull self, ino_t id, InodeRef _Nullable * _Nonnull pOutNode)
{
    mtx_lock(&self->inLock);
    const errno_t err = _Filesystem_AcquireNodeWithId(self, id, pOutNode);
    mtx_unlock(&self->inLock);
    return err;
}

InodeRef _Nonnull _Locked Filesystem_ReacquireNode(FilesystemRef _Nonnull self, InodeRef _Nonnull pNode)
{
    mtx_lock(&self->inLock);
    pNode->useCount++;
    mtx_unlock(&self->inLock);

    return pNode;
}

errno_t Filesystem_RelinquishNode(FilesystemRef _Nonnull self, InodeRef _Nullable pNode)
{
    decl_try_err();

    if (pNode == NULL) {
        return EOK;
    }
    
    mtx_lock(&self->inLock);

    if (pNode->useCount == 1) {
        // We know that no one else has a reference to the inode. So taking its
        // lock here will not block us here
        Inode_Lock(pNode);

        // Update the node state
        if (pNode->linkCount == 0) {
            pNode->state = kInodeState_Deleting;
        }
        else if (Inode_IsModified(pNode)) {
            pNode->state = kInodeState_Writeback;
        }

        if (pNode->state == kInodeState_Writeback || pNode->state == kInodeState_Deleting) {
            // Drop the inode management lock. The writeback may be done
            // synchronously and may be time consuming. Don't block other processes
            // from acquiring/relinquishing inodes in the meantime 
            mtx_unlock(&self->inLock);

            if (!Filesystem_IsReadOnly(self)) {
                err = Inode_Writeback(pNode);
            }
            else {
                err = EROFS;
            }

            mtx_lock(&self->inLock);

            // Someone else may have acquired the node while we were writing it
            // back. It stays cached in this case. Note that this doesn't lose
            // their changes: they can only modify the node after we've dropped
            // the inode lock. Their relinquish has to wait for the inode
            // management lock that we hold until after we've dropped our
            // reference below. So it sees a use count of 1 and writes their
            // changes back. A deleted node stays in the deleting state so that
            // no one can acquire it anymore.
            if (pNode->state == kInodeState_Writeback) {
                pNode->state = kInodeState_Cached;
            }
        }
        Inode_Unlock(pNode);
    }


    // Let the filesystem destroy or retire the inode if no more references
    // exist to it. Note, that we do the writeback of a node above outside of
    // holding the inode management lock. So someone else might actually have
    // taken out a new reference on the note that we wrote back. Thus the use
    // count of that note would now be > 1 again and we won't free it here.
    if (pNode->useCount <= 0) {
        abort();
    }

    bool doDestroy = false;
    pNode->useCount--;
    if (pNode->useCount == 0) {
        deque_remove(&self->inCached[IN_CACHED_HASH_INDEX(Inode_GetId(pNode))], &pNode->sibling);
        self->inCachedCount--;
        doDestroy = true;
    }

    mtx_unlock(&self->inLock);

    if (doDestroy) {
        Filesystem_OnRelinquishNode(self, pNode);
    }

    return err;
}

errno_t Filesystem_onAcquireNode(FilesystemRef _Nonnull self, ino_t id, InodeRef _Nullable * _Nonnull pOutNode)
{
    return EIO;
}

errno_t Filesystem_onWritebackNode(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pNode)
{
    return EIO;
}

void Filesystem_onRelinquishNode(FilesystemRef _Nonnull self, InodeRef _Nonnull pNode)
{
    Inode_Destroy(pNode);
}

// Writes all modified inodes that are currently cached (acquired by someone)
// back to disk. Nodes that aren't acquired anymore are written back when they
// are relinquished for the last time.
// We process one node at a time: we take out a reference on a modified node
// while holding the inode management lock, drop the lock, write the node back
// under its own lock and then relinquish it. We rescan the hash chain after
// every node since the chain may change while we don't hold the lock. Writing a
// node back clears its modified flags, so it isn't picked again unless someone
// modifies it again in the meantime. The number of nodes that we write back per
// chain is limited to the length of the chain when we started so that we can't
// livelock on a node that someone keeps modifying.
// Note that reading the inode flags without holding the inode lock is fine
// here. We just use them to decide whether a node is worth locking. We check
// them again with the inode lock held.
// Tries to write all nodes back even if some of them fail. Returns the first error.
errno_t Filesystem_syncNodes(FilesystemRef _Nonnull self)
{
    decl_try_err();

    if (Filesystem_IsReadOnly(self)) {
        return EOK;
    }

    for (size_t i = 0; i < IN_CACHED_HASH_CHAINS_COUNT; i++) {
        size_t budget = 0;

        mtx_lock(&self->inLock);
        deque_for_each(&self->inCached[i], struct Inode, it,
            budget++;
        )

        while (budget > 0) {
            InodeRef pNode = NULL;

            deque_for_each(&self->inCached[i], struct Inode, it,
                InodeRef curNode = InodeFromHashChainPointer(it);

                if (curNode->state == kInodeState_Cached && Inode_IsModified(curNode)) {
                    pNode = curNode;
                    break;
                }
            )
            if (pNode == NULL) {
                break;
            }

            pNode->useCount++;
            budget--;
            mtx_unlock(&self->inLock);

            errno_t err1 = EOK;
            Inode_Lock(pNode);
            if (Inode_IsModified(pNode)) {
                err1 = Inode_Writeback(pNode);
            }
            Inode_Unlock(pNode);
            const errno_t err2 = Filesystem_RelinquishNode(self, pNode);

            if (err == EOK) {
                err = (err1 != EOK) ? err1 : err2;
            }

            mtx_lock(&self->inLock);
        }
        mtx_unlock(&self->inLock);
    }

    return err;
}


errno_t Filesystem_Start(FilesystemRef _Nonnull self, const char* _Nonnull params)
{
    decl_try_err();
    FSProperties fs_props;

    mtx_lock(&self->inLock);
    switch (self->state) {
        case kFilesystemState_Active:   throw(EBUSY); break;
        case kFilesystemState_Stopped:  throw(ENXIO); break;
        default: break;
    }

    fs_props.rootDirectoryId = 0;
    fs_props.isReadOnly = true;

    err = Filesystem_OnStart(self, params, &fs_props);
    if (err == EOK) {
        self->rootDirectoryId = fs_props.rootDirectoryId;
        self->isReadOnly = fs_props.isReadOnly;
        self->state = kFilesystemState_Active;
    }

catch:
    mtx_unlock(&self->inLock);
    return err;
}

errno_t Filesystem_onStart(FilesystemRef _Nonnull self, const char* _Nonnull params, FSProperties* _Nonnull pOutProps)
{
    return EIO;
}

errno_t Filesystem_Stop(FilesystemRef _Nonnull self, bool forced)
{
    decl_try_err();

    mtx_lock(&self->inLock);
    if (self->state != kFilesystemState_Active) {
        throw(ENXIO);
    }
    if ((self->inCachedCount > 0 || self->inReadingCount > 0) && (!forced)) {
        throw(EBUSY);
    }

    err = Filesystem_OnStop(self);
    self->state = kFilesystemState_Stopped;

catch:
    mtx_unlock(&self->inLock);
    return err;
}

errno_t Filesystem_onStop(FilesystemRef _Nonnull self)
{
    return EOK;
}

errno_t Filesystem_Disconnect(FilesystemRef _Nonnull self)
{
    decl_try_err();

    mtx_lock(&self->inLock);
    switch (self->state) {
        case kFilesystemState_Idle:
            // Do nothing since the filesystem hasn't actually started yet
            break;

        case kFilesystemState_Active:
            // Can not be in active state
            abort();
            break;

        case kFilesystemState_Stopped:
            err = Filesystem_OnDisconnect(self);
            break;

        default:
            abort();
            break;
    }
    mtx_unlock(&self->inLock);

    return err;
}

errno_t Filesystem_onDisconnect(FilesystemRef _Nonnull self)
{
    return (self->container) ? FSContainer_Disconnect(self->container) : EOK;
}

bool Filesystem_IsOnlyNodeInUse(FilesystemRef _Nonnull self, InodeRef _Nonnull pNode)
{
    mtx_lock(&self->inLock);
    const bool ok = (self->inCachedCount == 1 && self->inReadingCount == 0 && pNode->useCount == 1) ? true : false;
    mtx_unlock(&self->inLock);

    return ok;
}

bool Filesystem_CanDestroy(FilesystemRef _Nonnull self)
{
    bool ok;

    mtx_lock(&self->inLock);
    if (self->state == kFilesystemState_Active) {
        ok = false;
    }
    else if (self->inCachedCount > 0 || self->inReadingCount > 0) {
        ok = false;
    }
    else {
        ok = true;
    }
    mtx_unlock(&self->inLock);
    
    return ok;
}

size_t Filesystem_getNodeBlockSize(FilesystemRef _Nonnull self, InodeRef _Locked _Nonnull node)
{
    if (self->container) {
        return FSContainer_GetBlockSize(self->container);
    }
    else {
        return 0;
    }
}

errno_t Filesystem_getInfo(FilesystemRef _Nonnull self, int flavor, fs_info_ref _Nonnull pOutInfo)
{
    if (self->container) {
        return FSContainer_GetInfo(self->container, flavor, pOutInfo);
    }
    else {
        return EINVAL;
    }
}

errno_t Filesystem_getProperty(FilesystemRef _Nonnull self, int flavor, char* _Nonnull buf, size_t bufSize)
{
    if (self->container) {
        return FSContainer_GetProperty(self->container, flavor, buf, bufSize);
    }
    else {
        return EINVAL;
    }
}

errno_t Filesystem_setLabel(FilesystemRef _Nonnull self, const char* _Nonnull buf)
{
    return ENOTSUP;
}


errno_t Filesystem_AcquireRootDirectory(FilesystemRef _Nonnull self, InodeRef _Nullable * _Nonnull pOutDir)
{
    decl_try_err();

    mtx_lock(&self->inLock);
    if (self->state == kFilesystemState_Active) {
        err = _Filesystem_AcquireNodeWithId(self, self->rootDirectoryId, pOutDir);
    }
    else {
        err = ENXIO;
    }
    mtx_unlock(&self->inLock);
    return err;
}

errno_t Filesystem_acquireParentNode(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pNode, InodeRef _Nullable * _Nonnull pOutParent)
{
    decl_try_err();
    const ino_t pnid = Inode_GetParentId(pNode);

    if (pnid != 0) {
        err = Filesystem_AcquireNodeWithId(self, pnid, pOutParent);
    }
    else {
        *pOutParent = NULL;
        err = ENOTSUP;
    }

    return err;
}

errno_t Filesystem_acquireNodeForName(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pDir, const PathComponent* _Nonnull pName, DirectoryEntryInsertionHint* _Nullable pDirInsHint, InodeRef _Nullable * _Nullable pOutNode)
{
    if (pOutNode) {
        *pOutNode = NULL;
    }
    
    if (pName->count == 2 && pName->name[0] == '.' && pName->name[1] == '.') {
        return EIO;
    } else {
        return ENOENT;
    }
}

errno_t Filesystem_getNameOfNode(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pDir, ino_t id, MutablePathComponent* _Nonnull pName)
{
    pName->count = 0;
    return EIO;
}

errno_t Filesystem_createNode(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pDir, const PathComponent* _Nonnull pName, DirectoryEntryInsertionHint* _Nullable pDirInsertionHint, uid_t uid, gid_t gid, fs_ftype_t ftype, fs_perms_t fsperms, InodeRef _Nullable * _Nonnull pOutNode)
{
    return EIO;
}

errno_t Filesystem_unlink(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked target, InodeRef _Nonnull _Locked dir)
{
    return EACCESS;
}

errno_t Filesystem_move(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pSrcNode, InodeRef _Nonnull _Locked pSrcDir, InodeRef _Nonnull _Locked pDstDir, const PathComponent* _Nonnull pNewName, InodeRef _Nullable _Locked pReplacedNode, uid_t uid, gid_t gid, const DirectoryEntryInsertionHint* _Nonnull pDirInstHint)
{
    return EACCESS;
}

errno_t Filesystem_rename(FilesystemRef _Nonnull self, InodeRef _Nonnull _Locked pSrcNode, InodeRef _Nonnull _Locked pSrcDir, const PathComponent* _Nonnull pNewName, InodeRef _Nullable _Locked pReplacedNode, uid_t uid, gid_t gid)
{
    return EACCESS;
}

errno_t Filesystem_sync(FilesystemRef _Nonnull self)
{
    // Write as much as we can and return the first error
    const errno_t err1 = Filesystem_SyncNodes(self);
    const errno_t err2 = Filesystem_OnSync(self);
    const errno_t err3 = (self->container) ? FSContainer_Sync(self->container) : EOK;

    if (err1 != EOK) {
        return err1;
    }
    return (err2 != EOK) ? err2 : err3;
}

errno_t Filesystem_onSync(FilesystemRef _Nonnull self)
{
    return EOK;
}


class_func_defs(Filesystem, Object,
override_func_def(deinit, Filesystem, Object)
func_def(onAcquireNode, Filesystem)
func_def(onWritebackNode, Filesystem)
func_def(onRelinquishNode, Filesystem)
func_def(syncNodes, Filesystem)
func_def(onStart, Filesystem)
func_def(onStop, Filesystem)
func_def(onDisconnect, Filesystem)
func_def(getNodeBlockSize, Filesystem)
func_def(getInfo, Filesystem)
func_def(getProperty, Filesystem)
func_def(setLabel, Filesystem)
func_def(acquireParentNode, Filesystem)
func_def(acquireNodeForName, Filesystem)
func_def(getNameOfNode, Filesystem)
func_def(createNode, Filesystem)
func_def(unlink, Filesystem)
func_def(move, Filesystem)
func_def(rename, Filesystem)
func_def(sync, Filesystem)
func_def(onSync, Filesystem)
);
