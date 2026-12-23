// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <hd/hd.h>
#include <errno.h>


#define COPY_BUF_SIZE   4096
static char g_copy_buf[COPY_BUF_SIZE];


/* Intermediate host paths. Static, so neither reentrant nor thread-safe. */
static char g_cp_path[HD_PATH_MAX];
static char g_cp_tmp[HD_PATH_MAX];


static int copy_file(dd_disk_t _Nonnull disk, const char* _Nonnull src_path, const char* _Nonnull dst_path)
{
    dd_fd_t sp = NULL;
    FILE* dp = NULL;
    int r = -1;

    sp = dd_open(disk, src_path, DDO_RDONLY);
    if (sp == NULL) {
        return -1;
    }

    dp = hd_fopen(dst_path, "wb");
    if (dp) {
        for (;;) {
            const ssize_t nBytesRead = dd_read(sp, g_copy_buf, sizeof(g_copy_buf));

            if (nBytesRead <= 0) {
                r = (nBytesRead < 0) ? -1 : 0;
                break;
            }

            if (fwrite(g_copy_buf, 1, nBytesRead, dp) != (size_t)nBytesRead) {
                r = -1;
                break;
            }
        }

        // fclose() flushes the remaining data and may fail. Keep the first error
        const int saved = errno;
        const int r2 = fclose(dp);
        if (r < 0) {
            errno = saved;
        }
        else if (r2 != 0) {
            r = -1;
        }
    }

    const int saved = errno;
    dd_close(sp);
    errno = saved;

    return r;
}


static int copy_file_hierarchy(dd_disk_t _Nonnull disk, const char * _Nonnull src_path, const char * _Nonnull dst_path)
{
    dd_rdir_t it;
    const dd_rdir_entry_t *e;
    int r;

    if (hd_create_dir(dst_path, NULL) < 0) {
        return -1;
    }

    it = dd_rdir_open(disk, src_path);
    if (it == NULL) {
        return -1;
    }

    while ((r = dd_rdir_next(it, &e)) == 0) {
        if (e->type == DD_RDIR_TYPE_END_DIRECTORY) {
            continue;
        }

        g_cp_tmp[0] = '\0';
        if (hd_path_append(g_cp_tmp, sizeof(g_cp_tmp), dst_path) < 0
            || hd_path_append(g_cp_tmp, sizeof(g_cp_tmp), e->rel_path) < 0) {
            r = -1;
            break;
        }
        const char *src = e->full_path;
        const char* dst = g_cp_tmp;

        switch (e->type) {
        case DD_RDIR_TYPE_BEGIN_DIRECTORY:
            r = hd_create_dir(dst, NULL);
            break;

        case DD_RDIR_TYPE_FILE:
            r = copy_file(disk, src, dst);
            break;

        default:
            // Links and other special files are skipped
            break;
        }

        if (r < 0) {
            break;
        }
    }

    const int saved = errno;
    dd_rdir_close(it);
    errno = saved;

    return (r < 0) ? -1 : 0;
}


static int do_copy(dd_disk_t _Nonnull disk, const char * _Nonnull src_path, const char * _Nonnull dst_path, bool bRecursive)
{
    const char *target = dst_path;
    int src_kind, dst_kind;

    if (src_path[0] == '\0' || dst_path[0] == '\0') {
        errno = ENOENT;
        return -1;
    }

    /* The source */
    src_kind = dd_path_kind(disk, src_path);
    if (src_kind < 0) {
        return -1;
    }
    if (src_kind == DD_KIND_NONE) {
        errno = ENOENT;
        return -1;
    }
    if (dd_ends_with_separator(src_path) && src_kind != DD_KIND_DIRECTORY) {
        errno = ENOTDIR;            /* "file/" */
        return -1;
    }
    if (src_kind == DD_KIND_DIRECTORY && !bRecursive) {
        errno = EISDIR;             /* a directory needs -R */
        return -1;
    }

    /* The destination */
    dst_kind = hd_path_kind(dst_path);
    if (dst_kind < 0) {
        return -1;
    }
    if (dst_kind == HD_KIND_DIRECTORY) {
        /* Copy into it: dst/<last component of src> */
        if (dd_last_path_component(g_cp_tmp, sizeof(g_cp_tmp), src_path) < 0) {
            return -1;
        }
        /* Appended to an empty path, dst_path is kept as is (an absolute one stays absolute) */
        g_cp_path[0] = '\0';
        if (hd_path_append(g_cp_path, sizeof(g_cp_path), dst_path) < 0
            || hd_path_append(g_cp_path, sizeof(g_cp_path), g_cp_tmp) < 0) {
            return -1;
        }
        target = g_cp_path;
    }
    else if (hd_ends_with_separator(dst_path)) {
        /* "dst/" must be an existing directory */
        errno = (dst_kind == HD_KIND_NONE) ? ENOENT : ENOTDIR;
        return -1;
    }
    else if (dst_kind == HD_KIND_OTHER && src_kind == DD_KIND_DIRECTORY) {
        errno = ENOTDIR;            /* a directory can't replace a non-directory */
        return -1;
    }
    /* Otherwise 'dst_path' doesn't exist and is created, or is a file that is overwritten */


    if (src_kind == DD_KIND_DIRECTORY) {
        return copy_file_hierarchy(disk, src_path, target);
    }
    else {
        return copy_file(disk, src_path, target);
    }
}

int cmd_pull(const char* _Nonnull dmgPath, const clap_string_array_t* _Nonnull paths, bool bRecursive)
{
    int r;

    if (paths->count < 2) {
        errno = ERANGE;
        return -1;
    }

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDONLY|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    const char* dst_path = paths->strings[paths->count - 1];
    r = hd_validate_path(dst_path);

    for (size_t i = 0; r == 0 && i < paths->count - 1; i++) {
        const char* src_path = paths->strings[i];

        r = dd_validate_path(src_path);
        if (r == 0) {
            r = do_copy(disk, src_path, dst_path, bRecursive);
        }
    }

    const int saved = errno;
    dd_close_disk(disk, 0);
    errno = saved;

    return r;
}
