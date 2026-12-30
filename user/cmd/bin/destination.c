// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#include "destination.h"
#include <clap.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <serena/file.h>
#include <serena/path.h>


static char name_buf[FILENAME_MAX];


// Returns the last component of the path. Ignores slashes at the end of the path
static const char* _Nonnull get_name(const char* _Nonnull path, size_t* _Nonnull pOutLength)
{
    const char* end = path + strlen(path);

    while (end > path && end[-1] == PATH_SEPARATOR) {
        end--;
    }

    const char* name = end;
    while (name > path && name[-1] != PATH_SEPARATOR) {
        name--;
    }

    *pOutLength = end - name;
    return name;
}

// Returns true if an earlier source has the same name as the one at 'idx'
static bool is_duplicate(const char* _Nonnull * _Nonnull src_paths, size_t idx)
{
    size_t len, other_len;
    const char* name = get_name(src_paths[idx], &len);

    for (size_t i = 0; i < idx; i++) {
        const char* other_name = get_name(src_paths[i], &other_len);

        if (len == other_len && !memcmp(name, other_name, len)) {
            return true;
        }
    }
    return false;
}

int destination_check(const char* _Nonnull cmd_name, const char* _Nonnull * _Nonnull src_paths, size_t count, const char* _Nonnull dst_path, bool* _Nonnull pOutIsDir)
{
    fs_attr_t attr;
    const int r = fs_attr(NULL, dst_path, &attr);

    *pOutIsDir = (r == 0 && attr.file_type == FS_FTYPE_DIR) ? true : false;
    if (count < 2) {
        return 0;
    }

    if (!*pOutIsDir) {
        clap_error(cmd_name, "%s: %s", dst_path, strerror((r == 0) ? ENOTDIR : errno));
        return -1;
    }

    // The second file would replace the first one
    for (size_t i = 1; i < count; i++) {
        if (is_duplicate(src_paths, i)) {
            clap_error(cmd_name, "%s: more than one source has this name", src_paths[i]);
            return -1;
        }
    }
    return 0;
}

int destination_make_path(char* _Nonnull buf, size_t buf_size, const char* _Nonnull dst_dir, const char* _Nonnull src_path)
{
    if (basename_r(name_buf, sizeof(name_buf), src_path) < 0
        || pathcopy_r(buf, buf_size, dst_dir) < 0
        || pathjoin_r(buf, buf_size, name_buf) < 0) {
        return -1;
    }
    return 0;
}
