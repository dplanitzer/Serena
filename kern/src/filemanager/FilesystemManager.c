// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "FilesystemManager.h"
#include <kdispatch/kdispatch.h>
#include <ext/queue.h>
#include <ext/nanotime.h>
#include <kern/kalloc.h>
#include <sched/mtx.h>


typedef struct fsentry {
    deque_node_t            node;
    FilesystemRef _Nonnull  fs;
} fsentry_t;

static void fsentry_destroy(fsentry_t* _Nullable self)
{
    if (self) {
        Object_Release(self->fs);
        self->fs = NULL;
        kfree(self);    
    }
}

static errno_t fsentry_create(FilesystemRef _Consuming _Nonnull fs, fsentry_t* _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    fsentry_t* self;

    try(kalloc_cleared(sizeof(fsentry_t), (void**)&self));
    self->fs = fs;

catch:
    *pOutSelf = self;
    return err;
}



// A filesystem is initially on the 'filesystems' list and this list owns the FS.
// Only filesystems on the filesystems list are synced to disk.
// If a filesystem is forced unmounted then its FS entry is moved over to the
// reaper queue.
typedef struct FilesystemManager {
    kdispatch_t _Nonnull    dq;
    mtx_t                   mtx;
    deque_t                 filesystems;    // deque_t<FSEntry>
    size_t                  fs_count;       // number of filesystems in 'filesystems'
    deque_t                 reaperQueue;    // deque_t<FSEntry>
    nanotime_t              bgInterval;
    mtx_t                   syncMtx;        // held while syncing; taken before 'mtx'
} FilesystemManager;


static void _FilesystemManager_ScheduleAutoSync(FilesystemManagerRef _Nonnull self);



FilesystemManagerRef _Nonnull gFilesystemManager;

errno_t FilesystemManager_Create(FilesystemManagerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    FilesystemManagerRef self;

    try(kalloc_cleared(sizeof(FilesystemManager), (void**)&self));
    mtx_init(&self->mtx);
    mtx_init(&self->syncMtx);
    nanotime_from_sec(&self->bgInterval, 30);

catch:
    *pOutSelf = self;
    return err;
}

errno_t FilesystemManager_Start(FilesystemManagerRef _Nonnull self)
{
    decl_try_err();
    kdispatch_attr_t attr = KDISPATCH_ATTR_INIT_SERIAL_URGENT(KDISPATCH_PRI_LOWEST, "fs");

    err = kdispatch_create(&attr, &self->dq);
    if (err == EOK) {
        _FilesystemManager_ScheduleAutoSync(self);
    }

    return err;
}


errno_t FilesystemManager_RegisterFilesystem(FilesystemManagerRef _Nonnull self, FilesystemRef _Nonnull fs)
{
    decl_try_err();
    fsentry_t* entry = NULL;

    try(fsentry_create(fs, &entry));

    mtx_lock(&self->mtx);
    deque_add_last(&self->filesystems, &entry->node);
    self->fs_count++;
    mtx_unlock(&self->mtx);

catch:
    return err;
}

static fsentry_t* _Nullable _fsentry_for_fsid(FilesystemManagerRef _Locked _Nonnull self, fsid_t fsid)
{
    deque_for_each(&self->filesystems, fsentry_t, it,
        if (Filesystem_GetId(it->fs) == fsid) {
            return it;
        }
    )

    return NULL;
}

errno_t FilesystemManager_DeregisterFilesystem(FilesystemManagerRef _Nonnull self, FilesystemRef _Nonnull fs)
{
    const errno_t err = Filesystem_Disconnect(fs);

    if (Filesystem_CanDestroy(fs)) {
        // Destroy the FS now
        mtx_lock(&self->mtx);
        fsentry_t* ep = _fsentry_for_fsid(self, Filesystem_GetId(fs));

        deque_remove(&self->filesystems, &ep->node);
        self->fs_count--;
        mtx_unlock(&self->mtx);
        fsentry_destroy(ep);
    }
    else {
        // Hand the FS over to our reaper queue
        mtx_lock(&self->mtx);
        fsentry_t* ep = _fsentry_for_fsid(self, Filesystem_GetId(fs));

        deque_remove(&self->filesystems, &ep->node);
        deque_add_last(&self->reaperQueue, &ep->node);
        self->fs_count--;
        mtx_unlock(&self->mtx);
    }

    return err;
}

FilesystemRef _Nullable FilesystemManager_CopyFilesystemForId(FilesystemManagerRef _Nonnull self, fsid_t id)
{
    FilesystemRef fs = NULL;

    mtx_lock(&self->mtx);
    fsentry_t* ep = _fsentry_for_fsid(self, id);

    if (ep) {
        fs = Object_Retain(ep->fs);
    }
    mtx_unlock(&self->mtx);
    
    return fs;
}

errno_t FilesystemManager_GetFilesystemIds(FilesystemManagerRef _Nonnull self, fsid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore)
{
    decl_try_err();
    size_t idx = 0;

    if (bufSize < 1) {
        return ERANGE;
    }

    mtx_lock(&self->mtx);
    // Leave room for the terminating 0
    deque_for_each(&self->filesystems, fsentry_t, it,
        if (idx >= bufSize-1) {
            break;
        }
        buf[idx++] = Filesystem_GetId(it->fs);
    )

    buf[idx] = 0;
    *out_hasMore = (self->fs_count > idx) ? 1 : 0;
    mtx_unlock(&self->mtx);

    return err;
}

size_t FilesystemManager_GetFilesystemCount(FilesystemManagerRef _Nonnull self)
{
    mtx_lock(&self->mtx);
    const size_t r = self->fs_count;
    mtx_unlock(&self->mtx);
    return r;
}

// Returns a strong reference to the registered filesystem with the smallest id
// that is greater than 'id'. Returns NULL if no such filesystem exists.
static FilesystemRef _Nullable _FilesystemManager_CopyNextFilesystem(FilesystemManagerRef _Nonnull self, fsid_t id)
{
    FilesystemRef fs = NULL;

    mtx_lock(&self->mtx);
    deque_for_each(&self->filesystems, fsentry_t, it,
        const fsid_t curId = Filesystem_GetId(it->fs);

        if (curId > id && (fs == NULL || curId < Filesystem_GetId(fs))) {
            fs = it->fs;
        }
    )
    if (fs) {
        Object_Retain(fs);
    }
    mtx_unlock(&self->mtx);

    return fs;
}

// Syncs the registered filesystems one at a time in the order of their ids. We
// hold a strong reference to a filesystem while we sync it but we do not hold
// the manager lock. Syncing may block for a long time on slow disks and we don't
// want to block (de)registration and filesystem lookups meanwhile. Filesystems
// that are registered while we're syncing may or may not be synced in this
// round; filesystems that are deregistered while we're syncing are skipped.
// Note that a filesystem may be stopped while we sync it. That's fine: a stopped
// filesystem has no acquired inodes left and its container ignores syncs once
// it is disconnected.
// Only one sync runs at a time. Otherwise fs_sync() could miss an inode that the
// background sync has already marked as clean but not yet written to the disk cache.
errno_t FilesystemManager_Sync(FilesystemManagerRef _Nonnull self)
{
    decl_try_err();
    fsid_t lastId = 0;

    mtx_lock(&self->syncMtx);

    for (;;) {
        FilesystemRef fs = _FilesystemManager_CopyNextFilesystem(self, lastId);

        if (fs == NULL) {
            break;
        }

        const errno_t err1 = Filesystem_Sync(fs);
        if (err == EOK) {
            err = err1;
        }

        lastId = Filesystem_GetId(fs);
        Object_Release(fs);
    }

    mtx_unlock(&self->syncMtx);

    return err;
}

static void _reap_fs(FilesystemManagerRef _Nonnull self, deque_t* _Nonnull queue, fsentry_t* _Nonnull ep)
{
    deque_remove(queue, &ep->node);
    fsentry_destroy(ep);
}

// Tries to stop and destroy filesystems that are on the reaper queue.
static void _reaper(FilesystemManagerRef _Nonnull self)
{
    deque_t queue;

    // Take a snapshot of the reaper queue so that we can do our work without
    // having to hold the lock.
    mtx_lock(&self->mtx);
    queue = self->reaperQueue;
    self->reaperQueue = DEQUE_INIT;
    mtx_unlock(&self->mtx);

    
    // Kill as many filesystems as we can
    if (!deque_empty(&queue)) {

        deque_for_each(&queue, fsentry_t, it,
            if (Filesystem_CanDestroy(it->fs)) {
                _reap_fs(self, &queue, it);
            }
        )


        // Put the rest back on the reaper queue
        mtx_lock(&self->mtx);
        deque_for_each(&queue, fsentry_t, it,
            deque_remove(&queue, &it->node);
            deque_add_first(&self->reaperQueue, &it->node);
        )
        mtx_unlock(&self->mtx);
    }
}

static void _do_bg_work(FilesystemManagerRef _Nonnull self)
{
    // Data that could not be written is reported by the next fs_sync() or fs_unmount()
    (void)FilesystemManager_Sync(self);
    _reaper(self);
}

// Schedule an automatic sync of cached blocks to the disk(s)
static void _FilesystemManager_ScheduleAutoSync(FilesystemManagerRef _Nonnull self)
{
    try_bang(kdispatch_repeating(self->dq, 0, &self->bgInterval, &self->bgInterval, (kdispatch_async_func_t)_do_bg_work, self));
}
