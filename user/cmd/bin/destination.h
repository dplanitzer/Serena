// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef destination_h
#define destination_h

#include <stdbool.h>
#include <stddef.h>
#include <_cmndef.h>

// Shared by the commands that move or copy one or more files to a destination:
//
// foo <src_path ...> <dst_path>
//
// The files go inside of the destination if this is an existing directory. The destination is
// the new path of the file otherwise. This is only possible if there is a single source.


// Checks whether all sources can go to the destination 'dst_path'. Sets 'pOutIsDir' to true if
// the files go inside of a directory. Prints an error for the command 'cmd_name' and returns -1
// if it is not possible. Nothing should be moved or copied in this case.
extern int destination_check(const char* _Nonnull cmd_name, const char* _Nonnull * _Nonnull src_paths, size_t count, const char* _Nonnull dst_path, bool* _Nonnull pOutIsDir);

// Creates the path of the file with the name of 'src_path' inside of the directory 'dst_dir'.
// Returns 0 on success and -1 with errno set otherwise.
extern int destination_make_path(char* _Nonnull buf, size_t buf_size, const char* _Nonnull dst_dir, const char* _Nonnull src_path);

#endif  /* destination_h */
