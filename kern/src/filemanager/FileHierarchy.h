// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef FileHierarchy_h
#define FileHierarchy_h

#include <kobj/Object.h>
#include <filemanager/ResolvedPath.h>
#include <filesystem/Filesystem.h>

#define kMaxPathLength          (PATH_MAX-1)
#define kMaxPathComponentLength NAME_MAX


// Represents and manages the file(system) hierarchy for a process. A process
// inherits its file hierarchy by default from its parent process.
// This class guarantees that the file hierarchy does not change while a path
// resolution is in progress.
final_class(FileHierarchy, Object);


// The path resolution mode
typedef enum PathResolution {
    // Returns the inode named by the path. This is the target node of the path.
    // An error and NULL is returned if no such node exists or if the node is
    // not accessible.
    kPathResolution_Target,

    // Returns the predecessor directory of the target and the last path
    // component of the path. The predecessor directory is the directory named
    // by the path component that comes immediately before the target path
    // component. NULL and a suitable error is returned if the predecessor of
    // the target can not be resolved.
    kPathResolution_PredecessorOfTarget
} PathResolution;


extern errno_t FileHierarchy_Create(FilesystemRef _Nonnull rootFS, FileHierarchyRef _Nullable * _Nonnull pOutSelf);

// Returns a strong reference to the root filesystem of the given file hierarchy.
extern FilesystemRef FileHierarchy_CopyRootFilesystem(FileHierarchyRef _Nonnull self);

// Returns the root directory of the given file hierarchy.
extern InodeRef _Nonnull FileHierarchy_AcquireRootDirectory(FileHierarchyRef _Nonnull self);


// Attaches the root directory of the filesystem 'fs' to the directory 'atDir'. 'atDir'
// must be a member of this file hierarchy and may not already have another filesystem
// attached to it.
extern errno_t FileHierarchy_AttachFilesystem(FileHierarchyRef _Nonnull self, FilesystemRef _Nonnull fs, InodeRef _Nonnull atDir);

// Detaches the filesystem who's directory 'dir' is attached to another filesystem.
// The detachment will fail if the filesystem which is attached to 'dir' hosts
// other attached filesystems or if it still has inodes in use (EBUSY). 'dir'
// is consumed in any case. 'forced' is ignored for now (forced detach is not
// supported yet).
// Returns the error of the first write whose data was lost if not all data of the
// filesystem has made it to the disk. The filesystem is detached in this case.
extern errno_t FileHierarchy_DetachFilesystemAt(FileHierarchyRef _Nonnull self, InodeRef _Consuming _Nonnull dir, bool forced);

// Locks/unlocks the rename lock. All operations that may change the parent of a
// node (rename and move) must hold this lock. This guarantees that the ancestor
// relationship between two directories can not change while the lock is held.
extern void FileHierarchy_LockRename(FileHierarchyRef _Nonnull self);
extern void FileHierarchy_UnlockRename(FileHierarchyRef _Nonnull self);

// Returns true if the given (directory) inode is an attachment point for another
// filesystem.
extern bool FileHierarchy_IsAttachmentPoint(FileHierarchyRef _Nonnull self, InodeRef _Nonnull inode);

// Returns true if 'node' is the directory 'dir' or a descendant of it. Walks
// from 'node' up to the root of the file hierarchy, crossing mount points.
// Permissions are not checked. Returns false if the walk fails.
extern bool FileHierarchy_IsDescendantOf(FileHierarchyRef _Nonnull self, InodeRef _Nonnull node, InodeRef _Nonnull dir);


// Returns a path from 'rootDir' to 'node' in 'buffer'. This function guarantees
// that it will always be able to produce a path if 'node' is a directory (assuming
// that the caller has the necessary permissions). However, some filesystem
// implementations are able to produce a path even if 'node' is a file or some
// other kind of inode. ENOTSUP is returned if a path can not be produced because
// the filesystem doesn't support doing that for the type of node that 'node' is.
extern errno_t FileHierarchy_GetPath(FileHierarchyRef _Nonnull self, InodeRef _Nonnull node, InodeRef _Nonnull rootDir, uid_t uid, gid_t gid, char* _Nonnull  pBuffer, size_t bufferSize);

// Looks up the inode named by the given path. The path may be relative or absolute.
// If it is relative then the resolution starts with the current working directory.
// If it is absolute then the resolution starts with the root directory. The path
// may contain the well-known name '.' which stands for 'this directory' and '..'
// which stands for 'the parent directory'. Note that this function does not allow
// you to leave the subtree rooted by the root directory. Any attempt to go to a
// parent of the root directory will send you back to the root directory.
// The caller of this function has to call PathResolverResult_Deinit() on the
// returned result when no longer needed, no matter whether this function has
// returned with EOK or some error.
extern errno_t FileHierarchy_AcquireNodeForPath(FileHierarchyRef _Nonnull self, PathResolution mode, const char* _Nonnull path, InodeRef _Nonnull rootDir, InodeRef _Nonnull cwDir, uid_t uid, gid_t gid, ResolvedPath* _Nonnull pResult);

#endif /* FileHierarchy_h */
