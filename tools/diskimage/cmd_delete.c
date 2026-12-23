// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <errno.h>
#include <string.h>


/* Returns true if the last component of 'path' is "." or "..". */
static int is_dot_name(const char *path)
{
    /* A longer component doesn't fit and fails with ENAMETOOLONG, so it can't be either. */
    char last[3];

    return dd_last_path_component(last, sizeof(last), path) == 0
        && (strcmp(last, ".") == 0 || strcmp(last, "..") == 0);
}


static int delete_file_hierarchy(dd_disk_t disk, const char *path, bool bRecursive)
{
    fs_attr_t attr, root_attr;
    dd_rdir_t it = NULL;
    const dd_rdir_entry_t *e;

    if (path == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (path[0] == '\0') {
        errno = ENOENT;     /* checked first: the last component of "" is "." */
        return -1;
    }
    /* Like rm, refuse "." and "..": the walk would empty a directory that can't be removed. */
    if (is_dot_name(path)) {
        errno = EINVAL;
        return -1;
    }

    if (dd_attr(disk, path, &attr) < 0) {
        return -1;
    }
    if (attr.file_type != FS_FTYPE_DIR) {
        /* a file or a link: never followed */
        return dd_remove(disk, path);
    }

    if (dd_attr(disk, "/", &root_attr) < 0) {
        return -1;
    }
    if (attr.fsid == root_attr.fsid && attr.ino == root_attr.ino) {
        /* don't allow deleting the root directory */
        errno = EBUSY;
        return -1;
    }

    if (!bRecursive) {
        /* complain that the user wants to delete a directory without the -r switch */
        errno = EISDIR;
        return -1;
    }


    it = dd_rdir_open(disk, path);
    if (it == NULL) {
        return -1;
    }

    errno = 0;
    while ((e = dd_rdir_next(it)) != NULL) {
        if (e->type == DD_RDIR_TYPE_BEGIN_DIRECTORY) {
            continue;   /* removed at its END entry, once its contents are gone */
        }
        /*
         * At END the directory is empty, and the iterator has already closed
         * it. Everything else is unlinked: files, links (never followed),
         * FIFOs, ...
         */
        if (dd_remove(disk, e->full_path) < 0 && errno != ENOENT) {
            break;
        }

        errno = 0;
    }

    const int saved = errno;
    dd_rdir_close(it);
    errno = saved;

    return (errno == 0) ? dd_remove(disk, path) : -1;
}

int cmd_delete(const char* _Nonnull dmgPath, bool bRecursive, const clap_string_array_t* _Nonnull paths)
{
    if (paths->count < 1) {
        errno = ERANGE;
        return -1;
    }

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDWR|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    int r = 0;
    for (size_t i = 0; r == 0 && i < paths->count; i++) {
        const char* cur_path = paths->strings[i];

        r = dd_validate_path(cur_path);
        if (r == 0) {
            r = delete_file_hierarchy(disk, cur_path, bRecursive);
        }
    }

    // Only write the disk image back if everything was deleted
    const int saved = errno;
    const int r2 = dd_close_disk(disk, (r == 0) ? DDC_SYNC : 0);
    if (r == 0) {
        r = r2;
    }
    else {
        errno = saved;
    }

    return r;
}
