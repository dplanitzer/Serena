// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef _SERENA_FILESYSTEM_H
#define _SERENA_FILESYSTEM_H 1

#include <_cmndef.h>
#include <kpi/filesystem.h>


// Returns information about the filesystem with id 'fsid'. 'flavor' selects the
// kinds of information that should be returned.
extern int fs_info(fsid_t fsid, int flavor, fs_info_ref _Nonnull info);

// Returns a filesystem property.
extern int fs_property(fsid_t fsid, int flavor, char* _Nonnull buf, size_t bufSize);


// Replaces the disk label of the filesystem with id 'fsid' with the new label
// 'label'.
extern int fs_setlabel(fsid_t fsid, const char* _Nonnull label);


// Mounts the object 'objectName' of type 'objectType' at the directory 'atDirPath'.
// 'params' are optional mount parameters that are passed to the filesystem to
// mount. Fails with ENOFS if the disk doesn't contain a filesystem that the OS
// recognizes and with e.g. EIO if the disk could not be read.
extern int fs_mount(const char* _Nonnull objectType, const char* _Nonnull objectName, const char* _Nonnull atDirPath, const char* _Nonnull params);

// Unmounts the filesystem mounted at the directory 'atDirPath'. All data that is
// still cached is written to the disk first. Fails with EBUSY if the filesystem
// is still in use. The filesystem stays mounted in this case. The filesystem is
// unmounted even if some of its data could not be written to the disk, either now
// or earlier. The function returns -1 in this case and 'errno' is set to the error
// of the first failed write, e.g. EIO, EROFS, ENOMEDIUM or EDISKCHANGE.
extern int fs_unmount(const char* _Nonnull atDirPath, int flags);


// Synchronously writes all cached data of all mounted filesystems to disk. Returns 0 on
// success. Returns -1 if some data of a mounted filesystem could not be written, either now
// or earlier, and sets 'errno' to the error of a failed write, e.g. EIO, EROFS, ENOMEDIUM or
// EDISKCHANGE. All other data is still written in this case. Data that is lost for good is
// reported until the filesystem is unmounted.
extern int fs_sync(void);

#endif /* _SERENA_FILESYSTEM_H */
