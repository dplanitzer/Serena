// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "FilesystemManager.h"
#include <driver/IOLib.h>
#include <ext/queue.h>
#include <ext/nanotime.h>
#include <hal/clock.h>
#include <kern/kalloc.h>
#include <sched/cnd.h>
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

static errno_t fsentry_create(FilesystemRef _Nonnull fs, fsentry_t* _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    fsentry_t* self;

    try(kalloc_cleared(sizeof(fsentry_t), (void**)&self));
    self->fs = Object_Retain(fs);

catch:
    *pOutSelf = self;
    return err;
}



// A filesystem is initially on the 'filesystems' list and this list owns the FS.
// Only filesystems on the filesystems list are synced to disk.
// If a filesystem is forced unmounted then its FS entry is moved over to the
// reaper queue.
// Syncing is done by the syncer vcpu. FilesystemManager_Sync() asks for a sync by
// incrementing the requested generation. The syncer sets the completed generation to
// the requested generation that it saw before it started to sync. A sync has been done
// once the completed generation has caught up with the generation of its request.
typedef struct FilesystemManager {
    mtx_t                   mtx;
    deque_t                 filesystems;    // deque_t<FSEntry>
    size_t                  fs_count;       // number of filesystems in 'filesystems'
    deque_t                 reaperQueue;    // deque_t<FSEntry>

    vcpu_t _Nonnull         syncer;
    nanotime_t              autoSyncInterval;
    mtx_t                   syncMtx;            // protects the fields below. Not held while syncing
    cnd_t                   syncRequested;      // the syncer waits here for work
    cnd_t                   syncDone;           // clients wait here for the completion of their sync
    unsigned int            requestedSyncGen;   // generation of the most recent sync request
    unsigned int            completedSyncGen;   // all sync requests up to this generation have been completed
    errno_t                 syncStatus;         // status of the most recently completed sync
} FilesystemManager;


static void _syncer_loop(FilesystemManagerRef _Nonnull self);



FilesystemManagerRef _Nonnull gFilesystemManager;

errno_t FilesystemManager_Create(FilesystemManagerRef _Nullable * _Nonnull pOutSelf)
{
    decl_try_err();
    FilesystemManagerRef self;

    try(kalloc_cleared(sizeof(FilesystemManager), (void**)&self));
    mtx_init(&self->mtx);
    mtx_init(&self->syncMtx);
    cnd_init(&self->syncRequested);
    cnd_init(&self->syncDone);
    nanotime_from_sec(&self->autoSyncInterval, 30);

catch:
    *pOutSelf = self;
    return err;
}

errno_t FilesystemManager_Start(FilesystemManagerRef _Nonnull self)
{
    decl_try_err();

    // Urgent because the data should get to the disk as soon as possible. The syncer
    // spends most of its time waiting for the disk. The lowest priority makes sure that
    // the disk drivers that do the actual work go first
    err = IOAcquireVirtualProcessor((vcpu_func_t)_syncer_loop, self, VCPU_QOS_URGENT, VCPU_PRI_LOWEST, &self->syncer);
    if (err == EOK) {
        IOResumeVirtualProcessor(self->syncer);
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
// Must only be called by the syncer vcpu. This guarantees that only one sync runs at a
// time. Otherwise a sync could miss an inode that another sync has already marked as
// clean but not yet written to the disk cache.
static errno_t _sync_filesystems(FilesystemManagerRef _Nonnull self)
{
    decl_try_err();
    fsid_t lastId = 0;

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

    return err;
}

errno_t FilesystemManager_Sync(FilesystemManagerRef _Nonnull self)
{
    decl_try_err();

    mtx_lock(&self->syncMtx);
    const unsigned int gen = ++self->requestedSyncGen;
    cnd_signal(&self->syncRequested);

    // Note that we look at the difference of the generations because the counters
    // may wrap around
    while ((int)(self->completedSyncGen - gen) < 0 && err == EOK) {
        err = cnd_wait_abortable(&self->syncDone, &self->syncMtx);
    }

    if (err == EOK) {
        // This may already be the status of a later sync. That's fine: it has
        // tried again to write whatever our sync wasn't able to write and it
        // reports data that is lost for good too
        err = self->syncStatus;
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

// The main loop of the syncer vcpu. Syncs all filesystems whenever someone asks for
// it and if no sync has happened for the duration of the auto sync interval.
static void _syncer_loop(FilesystemManagerRef _Nonnull self)
{
    nanotime_t now, deadline;

    mtx_lock(&self->syncMtx);

    for (;;) {
        clock_gettime(g_mono_clock, &now);
        nanotime_add(&deadline, &now, &self->autoSyncInterval);

        while (self->requestedSyncGen == self->completedSyncGen) {
            if (cnd_timedwait(&self->syncRequested, &self->syncMtx, &deadline) == ETIMEDOUT) {
                break;
            }
        }


        // This sync covers all requests that were made up to this point. A request
        // that arrives while we are syncing gets a sync of its own because we may
        // already be past the data that it cares about
        const unsigned int gen = self->requestedSyncGen;
        mtx_unlock(&self->syncMtx);

        const errno_t err = _sync_filesystems(self);

        mtx_lock(&self->syncMtx);
        self->syncStatus = err;
        self->completedSyncGen = gen;
        cnd_broadcast(&self->syncDone);
        mtx_unlock(&self->syncMtx);


        // No need to make anyone wait for this
        _reaper(self);

        mtx_lock(&self->syncMtx);
    }
}
