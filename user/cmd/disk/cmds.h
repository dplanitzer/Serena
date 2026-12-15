//
//  cmds.h
//  cmd/disk
//
//  Created by Dietmar Planitzer on 12/15/26.
//  Copyright © 2026 Dietmar Planitzer. All rights reserved.
//

#ifndef CMDS_H
#define CMDS_H 1

#include <stdbool.h>
#include <stdint.h>
#include <kpi/file.h>
#include <kpi/types.h>

// The commands and helpers below follow the standard C error model: they
// return 0 on success and -1 with errno set on failure. Cleanup code that runs
// after a failure saves and restores errno since it may overwrite it.

extern int cmd_format(bool bQuick, fs_perms_t rootDirPerms, uid_t rootDirUid, gid_t rootDirGid, const char* _Nonnull label, const char* _Nonnull diskPath);
extern int cmd_fsid(const char* _Nonnull path);
extern int cmd_info(const char* _Nonnull path);
extern int cmd_geometry(const char* _Nonnull path);
extern int cmd_mount(const char* _Nonnull diskPath, const char* _Nonnull atPath);
extern int cmd_unmount(const char* _Nonnull atPath, bool doForce);

// Returns the fsid of the current working directory if 'path' is an empty
// string and of the filesystem that owns 'path' otherwise (cmd_fsid.c).
extern int get_fsid(const char* _Nonnull path, fsid_t* _Nonnull pOutFsid);



// Utilities (utils.c)

// Large enough for any uint64_t value plus the unit postfix
#define FMT_BYTE_SIZE_BUFFER_SIZE   24

// Formats 'size' as a byte count with a K, M, G or T unit postfix. Rounds up to
// the next full unit. Returns 'buf'.
extern char* _Nonnull fmt_byte_size(uint64_t size, char* _Nonnull buf);

// Prints a table with a header line made up of the column labels and a single
// line of column values. Every column is as wide as the wider of its label and
// value. Labels are left aligned and values are right aligned. Columns are
// separated by two spaces.
extern void print_table(const char* _Nonnull labels[], const char* _Nonnull values[], int count);

#endif /* CMDS_H */
