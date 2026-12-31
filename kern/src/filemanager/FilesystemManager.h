// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef FilesystemManager_h
#define FilesystemManager_h

#include <filemanager/FileHierarchy.h>
#include <filesystem/Filesystem.h>


extern FilesystemManagerRef _Nonnull gFilesystemManager;

extern errno_t FilesystemManager_Create(FilesystemManagerRef _Nullable * _Nonnull pOutSelf);

// Starts the syncer vcpu, which writes the cached data of all filesystems to disk at
// regular intervals. FilesystemManager_Sync() must not be called before this.
extern errno_t FilesystemManager_Start(FilesystemManagerRef _Nonnull self);


// Registers the given filesystem. The filesystem manager takes out its own strong
// reference on the filesystem and holds on to it until the filesystem is deregistered.
// The caller keeps its reference and is still responsible for releasing it.
extern errno_t FilesystemManager_RegisterFilesystem(FilesystemManagerRef _Nonnull self, FilesystemRef _Nonnull fs);

// Deregister the given filesystem. This means that we tell the filesystem to
// disconnect from its underlying storage. We then try to destroy it. If this
// isn't possible because there are still inodes and/or filesystem channels
// active then we schedule the filesystem for future destruction.
// The filesystem is deregistered in any case. Returns EOK if all its data has made
// it to the storage and the error of the first write whose data was lost otherwise.
extern errno_t FilesystemManager_DeregisterFilesystem(FilesystemManagerRef _Nonnull self, FilesystemRef _Nonnull fs);

// Returns a strong reference to the filesystem with the given id; NULL if no
// such filesystem exists.
extern FilesystemRef _Nullable FilesystemManager_CopyFilesystemForId(FilesystemManagerRef _Nonnull self, fsid_t id);

// Returns the ids of all currently mounted filesystems.
extern errno_t FilesystemManager_GetFilesystemIds(FilesystemManagerRef _Nonnull self, fsid_t* _Nonnull buf, size_t bufSize, int* _Nonnull out_hasMore);

// Returns the number of registered filesystems.
extern size_t FilesystemManager_GetFilesystemCount(FilesystemManagerRef _Nonnull self);

// Syncs all filesystems and modified blocks to disk. The sync is done by the syncer
// vcpu and covers everything that was modified before this call. Blocks until it is
// done. A failure does not keep the other filesystems from being synced. Returns
// the first error or EABORTED if the caller was aborted while waiting. The sync goes
// on in this case.
extern errno_t FilesystemManager_Sync(FilesystemManagerRef _Nonnull self);

#endif /* FilesystemManager_h */
