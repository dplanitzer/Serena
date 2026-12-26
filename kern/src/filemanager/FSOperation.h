// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef FSOperation_h
#define FSOperation_h

#include <kobj/Object.h>
#include <kpi/attr.h>
#include <kpi/filesystem.h>
#include <kpi/uid.h>


typedef struct FSOperation {
    FileHierarchyRef _Nonnull   fileHierarchy;

    InodeRef _Nonnull           rootDirectory;
    InodeRef _Nonnull           workingDirectory;
    
    fs_perms_t                  umask;      // Mask of file permissions that should be filtered out from user supplied permissions when creating a file system object
    uid_t                       ruid;       // Real user identity inherited from the parent process / set at spawn time
    gid_t                       rgid;
} FSOperation;


extern void FSOperation_Init(FSOperationRef _Nonnull self, FileHierarchyRef _Nonnull pFileHierarchy, uid_t uid, gid_t gid, InodeRef _Nonnull pRootDir, InodeRef _Nonnull pWorkingDir, fs_perms_t umask);
extern void FSOperation_Deinit(FSOperationRef _Nonnull self);

extern uid_t FSOperation_GetRealUserId(FSOperationRef _Nonnull self);
extern gid_t FSOperation_GetRealGroupId(FSOperationRef _Nonnull self);


//
// Directories
//

// Looks up the directory at 'path' and returns it with an acquired reference if
// the caller has search permission for it. The caller must relinquish the
// returned directory once done with it.
extern errno_t FSOperation_AcquireDirectoryForPath(FSOperationRef _Nonnull self, const char* _Nonnull path, InodeRef _Nullable * _Nonnull pOutDir);

// Returns true if the receiver's working directory is the directory 'dir' or
// inside of it.
extern bool FSOperation_IsWorkingDirectoryInside(FSOperationRef _Nonnull self, InodeRef _Nonnull dir);

// Returns the current working directory in the form of a path. The path is
// written to the provided buffer 'pBuffer'. The buffer size must be at least as
// large as length(path) + 1.
extern errno_t FSOperation_GetWorkingDirectoryPath(FSOperationRef _Nonnull self, char* _Nonnull pBuffer, size_t bufferSize);

// Creates a new directory. 'permissions' are the file permissions that should be
// assigned to the new directory (modulo the file creation mask).
extern errno_t FSOperation_CreateDirectory(FSOperationRef _Nonnull self, const char* _Nonnull path, fs_perms_t fsperms);

// Opens the directory at the given path and returns an I/O channel that represents
// the open directory.
extern errno_t FSOperation_OpenDirectory(FSOperationRef _Nonnull self, const char* _Nonnull path, HandlerRef _Nullable * _Nonnull pOutHandler);


//
// Files
//

// Returns the current umask. Bits set in the umask are cleared in the mode used
// to create a file.
#define FSOperation_GetUMask(__self) \
(__self)->umask

// Creates a file in the given filesystem location.
extern errno_t FSOperation_CreateFile(FSOperationRef _Nonnull self, const char* _Nonnull pPath, fd_flags_t oflags, fs_perms_t fsperms, HandlerRef _Nullable * _Nonnull pOutHandler);

// Opens the given file or named resource. Opening directories is handled by the
// FSOperation_OpenDirectory() function.
extern errno_t FSOperation_OpenFile(FSOperationRef _Nonnull self, const char* _Nonnull pPath, fd_flags_t oflags, HandlerRef _Nullable * _Nonnull pOutHandler);

// Returns the attributes of the file at the given path.
extern errno_t FSOperation_GetAttributes(FSOperationRef _Nonnull self, const char* _Nonnull pPath, fs_attr_t* _Nonnull attr);

extern errno_t FSOperation_SetFilePermissions(FSOperationRef _Nonnull self, const char* _Nonnull path, fs_perms_t fsperms);

extern errno_t FSOperation_SetFileOwner(FSOperationRef _Nonnull self, const char* _Nonnull path, uid_t uid, gid_t gid);

extern errno_t FSOperation_SetFileTimestamps(FSOperationRef _Nonnull self, const char* _Nonnull path, const nanotime_t times[_Nullable 2]);

// Sets the length of an existing file. The file may either be reduced in size
// or expanded.
extern errno_t FSOperation_TruncateFile(FSOperationRef _Nonnull self, const char* _Nonnull path, off_t length);

// Returns EOK if the given file is accessible assuming the given access mode;
// returns a suitable error otherwise. If the mode is 0, then a check whether the
// file exists at all is executed.
extern errno_t FSOperation_CheckAccess(FSOperationRef _Nonnull self, const char* _Nonnull path, int mode);

// Unlinks the inode at the path 'pPath'.
extern errno_t FSOperation_Unlink(FSOperationRef _Nonnull self, const char* _Nonnull path, int mode);

// Renames the file or directory at 'pOldPath' to the new location 'pNewPath'.
extern errno_t FSOperation_Rename(FSOperationRef _Nonnull self, const char* pOldPath, const char* pNewPath);


//
// Filesystems
//
#ifndef __DISKIMAGE__
extern errno_t FSOperation_Mount(FSOperationRef _Nonnull self, const char* _Nonnull objectType, const char* _Nonnull objectName, const char* _Nonnull atDirPath, const char* _Nonnull params);
extern errno_t FSOperation_Unmount(FSOperationRef _Nonnull self, const char* _Nonnull atDirPath, int flags);

// Returns the path of 'node' relative to the root directory of the operation. The
// filesystem of the node must be able to do this for the type of the node. See
// FileHierarchy_GetPath().
extern errno_t FSOperation_GetPathForNode(FSOperationRef _Nonnull self, InodeRef _Nonnull node, char* _Nonnull buf, size_t bufSize);
extern errno_t FSOperation_GetPathForDriver(FSOperationRef _Nonnull self, IODriverRef _Nonnull driver, char* _Nonnull buf, size_t bufSize);
#endif  /* __DISKIMAGE__ */


//
// Internal
//

extern errno_t _FSOperation_OpenFile(FSOperationRef _Nonnull self, InodeRef _Nonnull _Locked pFile, fd_flags_t oflags);

#endif /* FSOperation_h */
