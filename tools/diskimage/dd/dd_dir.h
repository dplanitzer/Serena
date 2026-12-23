// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef DD_DIR_H
#define DD_DIR_H 1

#include <kpi/dir.h>
#include <kpi/types.h>
#include <dd/dd_types.h>

typedef struct dd_dir *dd_dir_t;


// Opens the directory at the filesystem location 'path' for reading. Call
// dd_closedir() once you are done with the directory.
// @Concurrency: Not Safe
extern dd_dir_t dd_opendir(dd_disk_t disk, const char* path);

// Closes the given directory descriptor.
// @Concurrency: Not Safe
extern int dd_closedir(dd_dir_t dir);

// Reads the next directory entry. Returns 0 and a pointer to the entry in
// 'pOutEntry' if it exists, 1 if no more entry exists in the directory and -1
// with errno set if an error occurred. 'pOutEntry' is set to NULL if no entry is
// returned. The entry stays valid until the next call.
// Call dd_rewinddir() to rewind to the beginning of the directory listing and to
// start over again with the reading process.
// @Concurrency: Not Safe
extern int dd_dirnext(dd_dir_t dir, const dir_entry_t** pOutEntry);

// Resets the read position of the directory identified by 'dir' to the beginning.
// The next dd_dirnext() call will start reading directory entries from the
// beginning of the directory. Rewinding a directory that was opened
// successfully doesn't fail.
// @Concurrency: Not Safe
extern void dd_rewinddir(dd_dir_t dir);

#endif /* DD_DIR_H */
