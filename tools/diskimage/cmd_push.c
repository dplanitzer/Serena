// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "diskimage.h"
#include <dd/dd.h>
#include <hd/hd.h>
#include <errno.h>
#include <string.h>
#include <kpi/fd.h>


#define COPY_BUF_SIZE   4096
static char g_copy_buf[COPY_BUF_SIZE];


/* Intermediate paths. Static, so neither reentrant nor thread-safe. */
static char g_cp_path[DD_PATH_MAX];
static char g_cp_tmp[DD_PATH_MAX];


static dd_fd_t create_file(dd_disk_t _Nonnull disk, const char* _Nonnull path, fs_perms_t fsperms, uid_t uid, gid_t gid)
{
    dd_fd_t fd = dd_open(disk, path, DDO_WRONLY|DDO_TRUNC);
    if ((fd == NULL) && (errno == ENOENT)) {
        fd = dd_create(disk, path, DDO_WRONLY, fsperms);
    }

    if (fd) {
        // Update the inode metadata
        if ((dd_chown(disk, path, uid, gid) < 0) || (dd_chperm(disk, path, fsperms) < 0)) {
            const int saved = errno;

            dd_close(fd);
            dd_remove(disk, path);
            errno = saved;
            fd = NULL;
        }
    }

    return fd;
}

// Returns the size of the file and moves the file position back to the start
static long get_file_size(FILE* _Nonnull fp)
{
    if (fseek(fp, 0l, SEEK_END) != 0) {
        return -1l;
    }

    const long size = ftell(fp);
    if (size < 0l || fseek(fp, 0l, SEEK_SET) != 0) {
        return -1l;
    }

    return size;
}

// Stores the file contiguously and enters it in the boot record if 'isBootFile'
// is true
static int copy_file(dd_disk_t _Nonnull disk, fs_perms_t fsperms, uid_t uid, gid_t gid, const char* _Nonnull src_path, const char* _Nonnull dst_path, bool isBootFile)
{
    dd_fd_t dp = NULL;
    FILE* sp = NULL;
    int r = -1;

    sp = hd_fopen(src_path, "rb");
    if (sp == NULL) {
        return -1;
    }
    
    dp = create_file(disk, dst_path, fsperms, uid, gid);
    if (dp) {
        if (isBootFile) {
            const long size = get_file_size(sp);

            r = (size < 0l) ? -1 : dd_preallocate(dp, size, FD_ALLOC_CONTIGUOUS);
        }
        else {
            r = 0;
        }

        while (r == 0) {
            const size_t nBytesRead = fread(g_copy_buf, 1, sizeof(g_copy_buf), sp);

            // Check for an error right away: errno belongs to this fread() call
            if (ferror(sp)) {
                r = -1;
                break;
            }
            if (nBytesRead == 0) {
                break;
            }

            if (dd_write_all(dp, g_copy_buf, nBytesRead) < 0) {
                r = -1;
                break;
            }
        }

        if (r == 0 && isBootFile) {
            r = dd_set_boot_file(disk, dp);
        }
    }

    const int saved = errno;
    dd_close(dp);
    fclose(sp);
    errno = saved;

    if (r < 0) {
        di_note_error_path(src_path);
    }
    return r;
}

static int create_directory(dd_disk_t _Nonnull disk, const char *path, int *created)
{
    if (!dd_makedir(disk, path, 0755)) {
        if (created) {
            *created = 1;
        }
        return 0;
    }
    if (errno != EEXIST) {
        return -1;
    }

    switch (dd_path_kind(disk, path)) {
        case DD_KIND_ERROR:
            return -1;

        case DD_KIND_OTHER:
            errno = ENOTDIR;
            return -1;
    }
    if (created) {
        *created = 0;
    }

    return 0;
}

// Appends the relative host path 'hd_path' to the disk image path in 'buf'. The
// components are appended one by one since the host may use a different path
// separator than the disk image: "a\b" on Windows becomes "a/b".
static int append_host_path(char* _Nonnull buf, size_t buf_size, const char* _Nonnull hd_path)
{
    hd_path_iter_t it = HD_PATH_ITER_INITIALIZER;
    char name[DD_PATH_MAX];

    while (!hd_path_next(&it, hd_path)) {
        if (it.length >= sizeof(name)) {
            errno = ENAMETOOLONG;
            return -1;
        }
        memcpy(name, it.start, it.length);
        name[it.length] = '\0';

        if (dd_path_append(buf, buf_size, name) < 0) {
            return -1;
        }
    }

    return 0;
}

static int copy_file_hierarchy(dd_disk_t _Nonnull disk, fs_perms_t fsperms, uid_t uid, gid_t gid, const char * _Nonnull src_path, const char * _Nonnull dst_path)
{
    hd_rdir_t it;
    const hd_rdir_entry_t *e;
    int r;

    if (create_directory(disk, dst_path, NULL) < 0) {
        return -1;
    }


    it = hd_rdir_open(src_path);
    if (it == NULL) {
        return -1;
    }

    while ((r = hd_rdir_next(it, &e)) == 0) {
        if (e->type == HD_RDIR_TYPE_END_DIRECTORY) {
            continue;
        }

        g_cp_tmp[0] = '\0';
        if (dd_path_append(g_cp_tmp, sizeof(g_cp_tmp), dst_path) < 0
            || append_host_path(g_cp_tmp, sizeof(g_cp_tmp), e->rel_path) < 0) {
            di_note_error_path(e->full_path);
            r = -1;
            break;
        }
        const char *src = e->full_path;
        const char* dst = g_cp_tmp;

        switch (e->type) {
        case HD_RDIR_TYPE_BEGIN_DIRECTORY:
            r = create_directory(disk, dst, NULL);
            break;

        case HD_RDIR_TYPE_FILE:
            r = copy_file(disk, fsperms, uid, gid, src, dst, false);
            break;

        default:
            // Links and other special files are skipped
            break;
        }

        if (r < 0) {
            di_note_error_path(src);
            break;
        }
    }

    const int saved = errno;
    hd_rdir_close(it);
    errno = saved;

    return (r < 0) ? -1 : 0;
}


static int do_copy(dd_disk_t _Nonnull disk, fs_perms_t fsperms, uid_t uid, gid_t gid, const char * _Nonnull src_path, const char * _Nonnull dst_path, bool bRecursive, bool isBootFile)
{
    const char *target = dst_path;
    int src_kind, dst_kind;

    if (src_path[0] == '\0' || dst_path[0] == '\0') {
        errno = ENOENT;
        return -1;
    }

    /* The source */
    src_kind = hd_path_kind(src_path);
    if (src_kind < 0) {
        return -1;
    }
    if (src_kind == HD_KIND_NONE) {
        errno = ENOENT;
        return -1;
    }
    if (hd_ends_with_separator(src_path) && src_kind != HD_KIND_DIRECTORY) {
        errno = ENOTDIR;            /* "file/" */
        return -1;
    }
    if (src_kind == HD_KIND_DIRECTORY && !bRecursive) {
        errno = EISDIR;             /* a directory needs -R */
        return -1;
    }

    /* The destination */
    dst_kind = dd_path_kind(disk, dst_path);
    if (dst_kind < 0) {
        return -1;
    }
    if (dst_kind == DD_KIND_DIRECTORY) {
        /* Copy into it: dst/<last component of src> */
        if (hd_last_path_component(g_cp_tmp, sizeof(g_cp_tmp), src_path) < 0) {
            return -1;
        }
        /* Appended to an empty path, dst_path is kept as is (an absolute one stays absolute) */
        g_cp_path[0] = '\0';
        if (dd_path_append(g_cp_path, sizeof(g_cp_path), dst_path) < 0
            || dd_path_append(g_cp_path, sizeof(g_cp_path), g_cp_tmp) < 0) {
            return -1;
        }
        target = g_cp_path;
    }
    else if (dd_ends_with_separator(dst_path)) {
        /* "dst/" must be an existing directory */
        errno = (dst_kind == DD_KIND_NONE) ? ENOENT : ENOTDIR;
        return -1;
    }
    else if (dst_kind == DD_KIND_OTHER && src_kind == HD_KIND_DIRECTORY) {
        errno = ENOTDIR;            /* a directory can't replace a non-directory */
        return -1;
    }
    /* Otherwise 'dst_path' doesn't exist and is created, or is a file that is overwritten */


    if (src_kind == HD_KIND_DIRECTORY) {
        return copy_file_hierarchy(disk, fsperms, uid, gid, src_path, target);
    }
    else {
        return copy_file(disk, fsperms, uid, gid, src_path, target, isBootFile);
    }
}


int cmd_push(const char* _Nonnull dmgPath, fs_perms_t fsperms, uid_t uid, gid_t gid, const clap_string_array_t* _Nonnull paths, bool bRecursive, bool isBootFile)
{
    int r;

    if (paths->count < 2) {
        errno = ERANGE;
        return -1;
    }

    dd_disk_t disk = dd_open_disk(dmgPath, DDO_RDWR|DDO_MOUNT, NULL);
    if (disk == NULL) {
        return -1;
    }

    const char* dst_path = paths->strings[paths->count - 1];
    r = dd_validate_path(dst_path);

    for (size_t i = 0; r == 0 && i < paths->count - 1; i++) {
        const char* src_path = paths->strings[i];

        r = hd_validate_path(src_path);
        if (r == 0) {
            r = do_copy(disk, fsperms, uid, gid, src_path, dst_path, bRecursive, isBootFile);
        }
        if (r < 0) {
            // A no-op if a more specific path was already recorded
            di_note_error_path(src_path);
        }
    }

    return di_commit_disk(disk, dmgPath, r);
}
