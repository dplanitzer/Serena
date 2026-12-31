// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef _SERENA_FILE_H
#define _SERENA_FILE_H 1

#include <kpi/_access.h>
#include <kpi/attr.h>
#include <kpi/file.h>
#include <serena/fd.h>

__CPP_BEGIN

// Opens an already existing file located at the filesystem location 'path'.
// Returns an error if the file does not exist or the caller lacks the necessary
// permissions to successfully open the file. 'oflags' specifies whether the file
// should be opened for reading and/or writing. 'O_APPEND' may be passed in
// addition to 'O_WRONLY' to force the system to always append any newly written
// data to the file. The file position is disregarded by the write function(s) in
// this case.
// Pass 'O_INFONLY' instead of 'O_RDONLY'/'O_WRONLY' to get information about a driver
// with the help of fd_cntl(). This works even if the driver is already in use by
// someone else and it requires no permissions for the driver. However, all functions
// that access data and all driver commands that aren't information commands fail with
// EBADF. EINVAL is returned if 'path' doesn't name a driver.
// @Concurrency: Safe
extern int fs_open(dir_t _Nullable wd, const char* _Nonnull path, fd_flags_t oflags);

// Creates an empty regular file if it doesn't already exists or truncates the
// contents of a file if it already exists. If the file already exists and
// O_EXCL is specified then the call fails instead of truncating the file.
// Either way, the file is opened for reading and/or writing after it has been
// created.
// @Concurrency: Safe
extern int fs_create_file(dir_t _Nullable wd, const char* _Nonnull path, fd_flags_t oflags, fs_perms_t fsperms);

// Returns the attributes of the filesystem object located at 'path'.
// @Concurrency: Safe
extern int fs_attr(dir_t _Nullable wd, const char* _Nonnull path, fs_attr_t* _Nonnull attr);


// Changes the file permission bits of the file or directory at 'path' to the
// file permissions encoded in 'fsperms'.
// @Concurrency: Safe
extern int fs_setperms(dir_t _Nullable wd, const char* _Nonnull path, fs_perms_t fsperms);

extern int fs_setowner(dir_t _Nullable wd, const char* _Nonnull path, uid_t uid, gid_t gid);


// Sets the access and modification date of the file at 'path'. The dates are
// set to the current time if 'times' is NULL.
// @Concurrency: Safe
extern int fs_settimes(dir_t _Nullable wd, const char* _Nonnull path, const nanotime_t times[_Nullable 2]);


// Truncates the file at the filesystem location 'path'. If the new length is
// greater than the size of the existing file, then the file is expanded and the
// newly added data range is zero-filled. If the new length is less than the
// size of the existing file, then the excess data is removed and the size of
// the file is set to the new length.
// @Concurrency: Safe
extern int fs_truncate(dir_t _Nullable wd, const char* _Nonnull path, off_t length);


// Removes the directory entry at 'path' from its containing directory. The
// object referenced by this directory entry is only deleted from the filesystem
// if this was the last directory entry referencing it. Note that filesystem
// objects are reference counted.
// If the object is a directory, then the directory must be empty before it can
// be deleted.
// @Concurrency: Safe
extern int fs_remove(dir_t _Nullable wd, const char* _Nonnull path);

// Renames the filesystem object at 'oldpath' to 'newpath' and moves it to
// another directory if necessary. Both paths are relative to the working
// directory 'wd'.
// @Concurrency: Safe
extern int fs_rename(dir_t _Nullable wd, const char* _Nonnull oldpath, const char* _Nonnull newpath);

// Checks whether the file at the filesystem location 'path' exists and whether
// it is accessible according to 'mode'. A suitable error is returned otherwise.
// @Concurrency: Safe
extern int fs_access(dir_t _Nullable wd, const char* _Nonnull path, int mode);

__CPP_END

#endif /* _SERENA_FILE_H */
